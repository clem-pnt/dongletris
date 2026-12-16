#!/usr/bin/env python3
"""Carte graphique de la puce : exécute ses ordres de dessin (voir puce/ecran.h) à la
taille de la fenêtre et lui transmet les clics. Ne décide ni des couleurs, ni des
positions, ni des animations.
Usage : fenetre.py [--record FICHIER] commande...   (la commande parle le protocole de 'tetris --pont')"""
import math, os, subprocess, sys, time
import cairo

VERSION, LARGEUR, HAUTEUR = 11, 240, 176
P_OUVRIR, P_PRESENT, P_REDESSINE, P_LACHER, P_RECORD = 0x11, 0x12, 0x14, 0x15, 0x16
P_G, P_D, P_M, P_HAUT, P_BAS = range(0x20, 0x25)
F_QUITTER, F_PRISE, F_ETAT = 1, 4, 32
FOND, RECT, CADRE, TEXTE, MOTIF, TAMPON, SERIE, CALQUE, FIN, PALETTE = range(1, 11)
TAILLES = {FOND: 3, RECT: 10, CADRE: 10, TAMPON: 5, SERIE: 7, CALQUE: 1, FIN: 1}
POLICE, CUR = "Cantarell", 15

def decouper(p):
    """Suite d'octets -> liste d'ordres. ValueError si elle est coupée ou inconnue."""
    r, i = [], 0
    while i < len(p):
        try: n = TAILLES.get(p[i]) or {TEXTE: lambda: 6 + p[i + 5], MOTIF: lambda: 3 + p[i + 2], PALETTE: lambda: 2 + 3 * p[i + 1]}[p[i]]()
        except (KeyError, IndexError): raise ValueError("ordre de dessin inconnu")
        if i + n > len(p): raise ValueError("ordre de dessin coupé")
        r.append(p[i:i + n]); i += n
    return r

def mele(c, m):
    m = m - 256 if m > 127 else m; k = abs(m) / 127; v = 1.0 if m > 0 else 0.0
    return tuple(x * (1 - k) + v * k for x in c)

class Record:
    """La clé oublie tout sans courant : le PC garde son record et le lui rend."""
    def __init__(s, nom):
        s.nom, s.v = nom, 0
        try: s.v = int(open(nom).read()) if nom else 0
        except (OSError, ValueError): pass
        if not 0 <= s.v < 1 << 32: s.v = 0
    def vu(s, p):
        """Un paquet de la puce : score, et record dans les réponses d'état."""
        v = int.from_bytes(p[12:16] if p[4] & F_ETAT and len(p) >= 16 else p[8:12], "little")
        if v <= s.v or not s.nom: return
        s.v = v
        try:
            os.makedirs(os.path.dirname(s.nom), exist_ok=True)
            with open(s.nom + ".neuf", "w") as f: f.write(f"{v}\n"); f.flush(); os.fsync(f.fileno())
            os.replace(s.nom + ".neuf", s.nom)
        except OSError as x: print("Record non enregistré :", x, file=sys.stderr); s.nom = ""

class Ecran:
    def __init__(s, l=1180, h=860):
        s.palette, s.motifs, s.images = [(0, 0, 0)] * 16, {}, {}
        s.attendu, s.etat, s.calque, s.en_calque = -1, bytes(12), [], None
        s.neuf = None; s.taille(l, h); s.base = s.surface()
    def taille(s, l, h):
        """Prend effet au prochain écran neuf ; d'ici là l'ancien est étiré."""
        s.l, s.h = max(l, 1), max(h, 1)
    def surface(s):
        s.k = min(s.l / LARGEUR, s.h / HAUTEUR); s.images = {}
        i = cairo.ImageSurface(cairo.Format.RGB24, s.l, s.h); g = cairo.Context(i)
        s.repere = ((s.l - LARGEUR * s.k) / 2, (s.h - HAUTEUR * s.k) / 2, s.k); s.placer(g); s.g = g
        return i
    def placer(s, g): x, y, k = s.repere; g.translate(x, y); g.scale(k, k)
    def paquet(s, p):
        """Renvoie (aucun trou, quelque chose à montrer)."""
        if len(p) < 12 or p[:2] != b"TC" or p[2] != VERSION: raise ValueError("version de la puce inattendue")
        s.etat = p[:12]
        if p[4] & F_ETAT: return True, False
        if p[3] and p[3] != s.attendu:
            ancien, s.attendu = s.attendu, -1
            return ancien < 0, False
        if p[3] == 0: s.neuf = s.surface(); s.en_calque = None
        s.attendu = 1 if p[3] == 255 else p[3] + 1; montrer = False
        for o in decouper(p[12:]):
            if o[0] == CALQUE: s.en_calque = []
            elif o[0] == FIN:  # tout est prêt : on montre d'un coup
                s.calque, s.en_calque, montrer = s.en_calque or [], None, True
                if s.neuf: s.base, s.neuf = s.neuf, None
            elif s.en_calque is not None: s.en_calque.append(o)
            else: s.ordre(s.g, o)
        return True, montrer
    def couleur(s, c, cur, m=0): return mele(s.palette[(cur if c == CUR else c) & 15], m)
    def ordre(s, g, o, cur=0, u=1.0):
        """u : unité des positions (un quart dans un motif)."""
        t = o[0]
        if t == PALETTE:
            for i in range(min(o[1], 15)): s.palette[i] = tuple(v / 255 for v in o[2 + 3 * i:5 + 3 * i])
        elif t == MOTIF: s.motifs[o[1]] = decouper(o[3:]); s.images = {}
        elif t == FOND:
            f = cairo.LinearGradient(0, 0, LARGEUR * .3, HAUTEUR)
            f.add_color_stop_rgb(0, *s.couleur(o[1], cur)); f.add_color_stop_rgb(1, *s.couleur(o[2], cur)); g.set_source(f); g.paint()
        elif t in (RECT, CADRE):
            x, y, l, h = (v * u for v in o[1:5]); r = min(o[5] / 4, l / 2, h / 2)
            g.new_path()
            if r: 
                for cx, cy, a in ((x + l - r, y + r, -1), (x + l - r, y + h - r, 0), (x + r, y + h - r, 1), (x + r, y + r, 2)):
                    g.arc(cx, cy, r, a * math.pi / 2, (a + 1) * math.pi / 2)
                g.close_path()
            else: g.rectangle(x, y, l, h)
            if t == CADRE:
                g.set_source_rgba(*s.couleur(o[6], cur, o[7]), o[8] / 255); g.set_line_width(o[9] / 4); g.stroke()
            else:
                f = cairo.LinearGradient(0, y, 0, y + h)
                f.add_color_stop_rgba(0, *s.couleur(o[6], cur, o[7]), o[9] / 255); f.add_color_stop_rgba(1, *s.couleur(o[6], cur, o[8]), o[9] / 255)
                g.set_source(f); g.fill()
        elif t == TEXTE:
            m = o[6:].decode("latin-1"); x, y, n = o[1], o[2], o[3] & 63
            g.select_font_face(POLICE, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD if o[3] & 0x80 else cairo.FONT_WEIGHT_NORMAL)
            g.set_font_size(n)
            if o[3] & 0x40: x -= g.text_extents(m).x_advance / 2
            g.set_source_rgb(*s.couleur(o[4], cur)); g.move_to(x, y + n); g.show_text(m)
        elif t == TAMPON: s.tampon(g, o[1], o[2], o[3], o[4])
        elif t == SERIE:
            for i in range(o[5]): s.tampon(g, o[1], o[2] + i * o[6], o[3], o[4])
    def tampon(s, g, motif, x, y, c):
        n = math.ceil(8 * s.k) + 1; i = s.images.get((motif, c))
        if not i:
            i = s.images[motif, c] = cairo.ImageSurface(cairo.Format.ARGB32, n, n); d = cairo.Context(i); d.scale(s.k, s.k)
            for o in s.motifs.get(motif, ()):
                if o[0] in (RECT, CADRE): s.ordre(d, o, c, .25)
        g.save(); g.translate(x, y); g.scale(1 / s.k, 1 / s.k); g.set_source_surface(i, 0, 0); g.paint(); g.restore()
    def dessiner(s, g, l, h):
        bl, bh = s.base.get_width(), s.base.get_height(); g.scale(l / bl, h / bh); g.set_source_surface(s.base, 0, 0); g.paint()
        if s.neuf is None:
            s.placer(g)
            for o in s.calque: s.ordre(g, o)

def main():
    import gi, signal
    gi.require_version("Gdk", "4.0"); gi.require_version("Gtk", "4.0"); gi.require_version("Graphene", "1.0")
    from gi.repository import Gdk, Gio, GLib, Graphene, Gtk
    if len(sys.argv) < 2: sys.exit(__doc__)
    a = sys.argv[1:]; record = Record(a[1] if a[0] == "--record" else "")
    if a[0] == "--record": a = a[2:]
    e = Ecran(); code = [0]
    pr = subprocess.Popen(a, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
    def envoyer(op):
        try: pr.stdin.write(bytes([op]) if isinstance(op, int) else op)
        except OSError: pass
    attente = [0]
    def demander(): attente[0] = 0; envoyer(P_REDESSINE); return False
    class Zone(Gtk.Widget):
        """Image dessinée avec cairo puis donnée à GTK : évite le module python3-gi-cairo."""
        def do_snapshot(z, snap):
            k = z.get_scale_factor(); l, h = z.get_width() * k, z.get_height() * k
            if l < 1 or h < 1: return
            if (l, h) != (e.l, e.h):  # la puce redessine tout une fois la taille stable
                e.taille(l, h)
                if attente[0]: GLib.source_remove(attente[0])
                attente[0] = GLib.timeout_add(120, demander)
            i = cairo.ImageSurface(cairo.Format.RGB24, l, h); e.dessiner(cairo.Context(i), l, h); i.flush()
            t = Gdk.MemoryTexture.new(l, h, Gdk.MemoryFormat.B8G8R8X8, GLib.Bytes.new(bytes(i.get_data())), i.get_stride())
            snap.append_texture(t, Graphene.Rect().init(0, 0, l / k, h / k))
    def activer(app):
        f = Gtk.ApplicationWindow(application=app, title="Tetris", default_width=1180, default_height=860)
        z = Zone(hexpand=True, vexpand=True); f.set_child(z); tampon = bytearray(); vu = [time.monotonic()]
        def arreter(message):
            print(message, file=sys.stderr); code[0] = 1; app.quit(); return False
        def recevoir(fd, cond):
            b = os.read(fd, 65536)
            if not b: code[0] = pr.wait(); app.quit(); return False
            tampon.extend(b); vu[0] = time.monotonic()
            while tampon and len(tampon) > tampon[0]:
                p = bytes(tampon[1:1 + tampon[0]]); del tampon[:1 + tampon[0]]
                try: ok, montrer = e.paquet(p)
                except ValueError as x: return arreter(x)
                record.vu(p)
                if not ok: envoyer(P_REDESSINE)
                if montrer: z.queue_draw()
                if p[4] & F_QUITTER: app.quit(); return False
            return True
        def present():
            if time.monotonic() - vu[0] > 4: return arreter("La clé ne répond plus.")
            if e.attendu < 0: envoyer(P_REDESSINE)
            envoyer(P_PRESENT); return True
        clic = Gtk.GestureClick(button=0)
        def appui(g, n, x, y):
            op = {1: P_G, 2: P_M, 3: P_D}.get(g.get_current_button())
            if op: envoyer(op)
        clic.connect("pressed", appui); z.add_controller(clic)
        mol = Gtk.EventControllerScroll(flags=Gtk.EventControllerScrollFlags.VERTICAL)
        mol.connect("scroll", lambda c, dx, dy: (dy and envoyer(P_BAS if dy > 0 else P_HAUT), True)[1]); z.add_controller(mol)
        # le curseur sort du jeu (vers la croix...) : souris rendue, sinon ses clics n'arrivent
        # jamais au PC ; il revient : reprise, la partie reste en pause
        sorti = [False]; mvt = Gtk.EventControllerMotion()
        def sortie(*_):
            if e.etat[4] & F_PRISE: sorti[0] = True; envoyer(P_LACHER)
        def retour(*_):
            if sorti[0] and f.is_active() and not e.etat[4] & F_PRISE: envoyer(P_G)
            sorti[0] = False
        mvt.connect("leave", sortie); mvt.connect("enter", retour); z.add_controller(mvt)
        f.connect("notify::is-active", lambda *_: None if f.is_active() else envoyer(P_LACHER))
        GLib.unix_fd_add_full(GLib.PRIORITY_DEFAULT, pr.stdout.fileno(), GLib.IOCondition.IN | GLib.IOCondition.HUP, recevoir)
        GLib.timeout_add(1000, present); f.present()
        if record.v: envoyer(bytes([P_RECORD]) + record.v.to_bytes(4, "little"))
        envoyer(P_OUVRIR)
    app = Gtk.Application(application_id="local.tetris.bt", flags=Gio.ApplicationFlags.NON_UNIQUE); app.connect("activate", activer)
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGINT, lambda: (app.quit(), False)[1])
    app.run([])
    try: pr.stdin.close()  # le pont rend la souris puis s'arrête
    except OSError: pass
    try: pr.wait(3)
    except subprocess.TimeoutExpired: pass
    sys.exit(code[0])

if __name__ == "__main__": main()
