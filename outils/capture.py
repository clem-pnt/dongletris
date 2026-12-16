#!/usr/bin/env python3
"""Enregistre les messages bruts de la souris Bluetooth pendant des gestes guidés.
Usage : sudo python3 outils/capture.py [hci0]
Écoute seulement, n'envoie rien. Ne garde que le contenu du canal ATT (Low Energy) ;
pour le reste (casque...), seulement le nombre de paquets. Résultat : capture-souris.txt"""
import os, select, socket, struct, sys, time

ETAPES = [("BOUGE la souris sans cliquer", 5), ("CLIC GAUCHE, plusieurs fois", 5), ("CLIC DROIT, plusieurs fois", 5),
          ("CLIC MOLETTE, plusieurs fois", 5), ("MOLETTE VERS LE HAUT", 5), ("MOLETTE VERS LE BAS", 5)]

class Tri:
    """Garde les paquets ATT, suites de fragments comprises."""
    def __init__(self): self.le, self.autres = set(), {}
    def garder(self, p):
        if len(p) < 5 or p[0] != 2: return None
        h, = struct.unpack_from("<H", p, 1)
        n, suite = h & 0xFFF, h >> 12 & 3 == 1
        if not suite and len(p) >= 9:
            (self.le.add if p[7:9] == b"\4\0" else self.le.discard)(n)
        if n in self.le: return p[1:]
        self.autres[n] = self.autres.get(n, 0) + 1
        return None

def filtre(a):
    """Pourquoi le firmware accepte ou non ce paquet (même test que lire_paquets)."""
    if a[1] & 0x30 == 0x10: return "suite de fragment"
    if a[6:8] != b"\4\0": return "autre canal"
    if a[8:9] != b"\x1B": return "ATT %02x, pas une notification" % a[8]
    if a[2:4] != b"\x0E\0" or a[4:6] != b"\x0A\0": return "notification de %d octets au lieu de 7" % (len(a) - 11)
    return "accepte"

def main():
    n = int((sys.argv[1] if len(sys.argv) > 1 else "hci0").removeprefix("hci"))
    if os.geteuid(): sys.exit("À lancer avec sudo.")
    s = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_RAW, socket.BTPROTO_HCI)
    s.setsockopt(0, 2, struct.pack("<IIIHxx", 1 << 2, 0, 0, 0))  # données ACL seulement
    s.bind((n,))
    nom = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "capture-souris.txt")
    if os.path.lexists(nom): os.unlink(nom)
    fd = os.open(nom, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o644)
    if "SUDO_UID" in os.environ: os.fchown(fd, int(os.environ["SUDO_UID"]), int(os.environ["SUDO_GID"]))
    tri, motifs, total = Tri(), {}, 0
    with os.fdopen(fd, "w") as f:
        print("Utilise seulement la souris BLUETOOTH.\n")
        for nom_etape, duree in ETAPES:
            for k in (3, 2, 1):
                print(f"\r\033[KDans {k} s : {nom_etape}", end="", flush=True); time.sleep(1)
            while select.select([s], [], [], 0)[0]: tri.garder(s.recv(2048))  # vide l'attente
            f.write(f"# {nom_etape}\n"); fin, vus = time.time() + duree, 0
            while (reste := fin - time.time()) > 0:
                print(f"\r\033[K>>> {nom_etape}   ({reste:.0f} s, {vus} messages)", end="", flush=True)
                if not select.select([s], [], [], min(reste, .2))[0]: continue
                a = tri.garder(s.recv(2048))
                if a is None: continue
                m = filtre(a); motifs[m] = motifs.get(m, 0) + 1; vus += 1
                f.write(f"{duree - reste:6.3f}  {a.hex(' ')}   {m}\n")
            print(f"\r\033[K{nom_etape} : {vus} messages"); total += vus
        f.write(f"# bilan {motifs} ; autres connexions (paquets, sans contenu) {tri.autres}\n")
    print(f"\n{total} messages de la souris.", *(f"\n  {v} x {m}" for m, v in motifs.items()))
    print("Enregistré dans", nom)

if __name__ == "__main__": main()
