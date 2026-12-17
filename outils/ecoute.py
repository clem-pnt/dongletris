#!/usr/bin/env python3
"""Mesure à quel rythme ce PC reçoit les annonces Bluetooth d'un autre appareil.
Sans droits ; écoute seulement, ne diffuse rien. Usage : ecoute.py [secondes]
L'appareil à suivre diffuse des données de fabricant 0xFFFF, ou un nom contenant « Duel »."""
import sys, time
from gi.repository import Gio, GLib
DUREE = int(sys.argv[1]) if len(sys.argv) > 1 else 60
BLUEZ, OBJETS, CLE, APPAREIL = "org.bluez", "org.freedesktop.DBus.ObjectManager", "org.bluez.Adapter1", "org.bluez.Device1"
bus, boucle = Gio.bus_get_sync(Gio.BusType.SYSTEM), GLib.MainLoop()
def appel(chemin, interface, methode, args=None): return bus.call_sync(BLUEZ, chemin, interface, methode, args, None, 0, 10000, None)
suivi, recus = None, []

def vu(chemin, p):
    """Une annonce reçue : BlueZ signale un changement, même si le contenu est le même."""
    global suivi
    cible = 0xFFFF in p.get("ManufacturerData", {}) or "duel" in (p.get("Name", "") + p.get("Alias", "")).lower()
    if cible and not suivi: suivi = chemin; print("Appareil trouvé, je mesure.", flush=True)
    if chemin != suivi or not ("RSSI" in p or "ManufacturerData" in p): return
    t = time.monotonic()
    if recus and t - recus[-1] < .005: return  # même annonce, signalée en deux fois
    recus.append(t)
    if len(recus) % 20 == 0: print(f"  {len(recus)} annonces reçues", flush=True)
def signal(b, qui, chemin, interface, nom, args, *_):
    a = args.unpack()
    if nom == "InterfacesAdded" and APPAREIL in a[1]: vu(a[0], a[1][APPAREIL])
    elif nom == "PropertiesChanged" and a[0] == APPAREIL: vu(chemin, a[1])

try: cles = sorted(c for c, i in appel("/", OBJETS, "GetManagedObjects").unpack()[0].items() if CLE in i)
except GLib.Error as x: sys.exit(f"Bluetooth injoignable : {x.message}")
if not cles: sys.exit("Aucun Bluetooth sur ce PC.")
for n in ("InterfacesAdded", "PropertiesChanged"): bus.signal_subscribe(BLUEZ, None, n, None, None, 0, signal)
try:
    appel(cles[0], CLE, "SetDiscoveryFilter", GLib.Variant("(a{sv})", ({"Transport": GLib.Variant("s", "le"), "DuplicateData": GLib.Variant("b", True)},)))
    appel(cles[0], CLE, "StartDiscovery")
except GLib.Error as x: sys.exit(f"Écoute impossible : {x.message}")
debut = time.monotonic(); print(f"J'écoute pendant {DUREE} secondes (Ctrl+C pour arrêter)...", flush=True)
GLib.timeout_add(DUREE * 1000, boucle.quit)
try: boucle.run()
except KeyboardInterrupt: pass
fin = time.monotonic()
try: appel(cles[0], CLE, "StopDiscovery")
except GLib.Error: pass
if len(recus) < 3: sys.exit(f"Seulement {len(recus)} annonce reçue : l'appareil diffuse-t-il bien ?")
ecarts = sorted(b - a for a, b in zip(recus, recus[1:] + [fin])); q = lambda x: ecarts[min(len(ecarts) - 1, int(x * len(ecarts)))]
print(f"\n{len(recus)} annonces en {fin - recus[0]:.0f} s, la première après {recus[0] - debut:.1f} s")
print(f"Attente entre deux : moitié du temps sous {q(.5):.2f} s, 9 fois sur 10 sous {q(.9):.2f} s, au pire {ecarts[-1]:.2f} s")
