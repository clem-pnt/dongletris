#!/usr/bin/env python3
"""Lancé par l'icône du paquet : vérifie la clé, propose l'installation, puis ouvre le jeu."""
import os, subprocess, sys, threading
import gi
gi.require_version("Gtk", "4.0")
from gi.repository import GLib, Gtk

ICI = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
ID = "io.github.clem_pnt.dongletris"
RECORD = os.path.join(GLib.get_user_data_dir(), "tetris-bt", "record")
FENETRE, DROITS = [sys.executable, f"{ICI}/pc/fenetre.py"], ["pkexec", f"{ICI}/droits/"]
INSTALLER = """Le jeu va s'installer dans la clé Bluetooth RTL8761BU branchée sur ce PC.

Les appareils Bluetooth seront coupés quelques secondes. La clé marche ensuite comme avant, \
avec le jeu en plus, chargé à chaque démarrage. Le fichier de Realtek n'est pas modifié et \
désinstaller le jeu remet tout en place.

C'est un projet d'amateur, essayé sur une seule clé."""

class Accueil(Gtk.Application):
    def __init__(s): super().__init__(application_id=ID); s.f = None
    def do_activate(s):
        if s.f: return s.f.present() if s.f.get_visible() else None  # partie en cours
        s.f = Gtk.ApplicationWindow(application=s, title="Dongletris", default_width=520, resizable=False)
        s.verifier()
    def page(s, titre, texte="", boutons=()):
        b = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=18, margin_top=28, margin_bottom=28, margin_start=32, margin_end=32)
        t = Gtk.Label(label=titre, wrap=True, xalign=0); t.add_css_class("title-2"); b.append(t)
        if texte: b.append(Gtk.Label(label=texte, wrap=True, xalign=0, max_width_chars=56))
        if not boutons: b.append(Gtk.Spinner(spinning=True, width_request=32, height_request=32))
        r = Gtk.Box(spacing=10, halign=Gtk.Align.END)
        for i, (nom, action) in enumerate(boutons):
            x = Gtk.Button(label=nom); x.connect("clicked", lambda _, a=action: a()); r.append(x)
            if i == len(boutons) - 1: x.add_css_class("suggested-action")
        b.append(r)
        s.f.set_default_widget(None); s.f.set_focus(None)  # avant de détruire l'ancienne page
        s.f.set_child(b); s.f.set_default_size(520, -1)
        if boutons: s.f.set_default_widget(x); x.grab_focus()
        s.f.present()
    def executer(s, commande, suite):
        """Lance une commande sans bloquer la fenêtre, puis suite(code, message)."""
        def fil():
            try: p = subprocess.run(commande, stdin=subprocess.DEVNULL, capture_output=True, text=True); r = p.returncode, p.stderr.strip()
            except OSError as x: r = 1, str(x)
            GLib.idle_add(lambda: (suite(*r), False)[1])
        threading.Thread(target=fil, daemon=True).start()
    def erreur(s, code, message):
        if commande_refusee(code): message = "L'autorisation n'a pas été donnée."
        s.page("Impossible de lancer le jeu", message or "Le jeu s'est arrêté sans explication.", (("Jouer sans la clé", s.simuler), ("Réessayer", s.verifier)))
    def verifier(s): s.executer([f"{ICI}/essai.sh", "pret"], s.verifie)
    def verifie(s, code, message):
        if code == 3: s.page("Installer le jeu sur la clé ?", INSTALLER, (("Jouer sans la clé", s.simuler), ("Installer", s.installer)))
        elif code: s.erreur(code, message)
        else: s.preparer()
    def droits(s, action): return [DROITS[0], DROITS[1] + action]
    def installer(s):
        s.page("Installation sur la clé…")
        s.executer(s.droits("installer"), lambda c, m: s.verifier() if commande_refusee(c) else s.erreur(c, m) if c else s.preparer())
    def preparer(s):
        s.page("Préparation de la clé…")
        s.executer(s.droits("preparer"), lambda c, m: s.erreur(c, m) if c else s.jouer(["--record", RECORD] + s.droits("pont")))
    def simuler(s): s.jouer([f"{ICI}/tetris", "--pont"])
    def jouer(s, commande):
        s.f.set_visible(False)
        s.executer(FENETRE + commande, lambda c, m: s.erreur(c, m) if c else s.quit())

def commande_refusee(code): return code in (126, 127)  # pkexec : annulé ou interdit

if __name__ == "__main__": sys.exit(Accueil().run([]))
