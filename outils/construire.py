#!/usr/bin/env python3
"""Insère l'image Tetris dans une copie du firmware Realtek. N'envoie rien à la clé."""
import hashlib, struct, sys
ORIGINE, IMAGE, ENTREE, SORTIE = sys.argv[1], sys.argv[2], int(sys.argv[3], 16), sys.argv[4]
SHA = "1d7a9597349ad89344fa16c1913d3e39e9a12e966e417ca16871bc79bbe59edb"
POS, LONG, BASE = 0x3780, 30204, 0x8010A000
CONFIG = bytes.fromhex("55ab23870000")

fw = open(ORIGINE, "rb").read()
if hashlib.sha256(fw).hexdigest() != SHA:
    sys.exit("Firmware d'origine inattendu : les adresses ne seraient pas valables.")
image = open(IMAGE, "rb").read()
patch, fin = bytearray(fw[POS:POS + LONG]), fw[POS + LONG:]
version = fw[8:12]
patch[-4:] = version  # ce que le noyau écrirait ici avec le fichier d'origine

# 0x8010e306 : lw v1,[0x8010e30c] ; jr v1 ; nop ; adresse
d = 0x8010E306 - BASE
assert patch[d:d + 10] == bytes.fromhex("09970891079000ef0563")
patch[d:d + 10] = struct.pack("<HHHI", 0xB302, 0xEB00, 0x6500, ENTREE | 1)

assert BASE + len(patch) == 0x801115FC  # adresse où Realtek lit la config
patch += CONFIG
patch += bytes(ENTREE - BASE - len(patch))
assert BASE + len(patch) == ENTREE
patch += image + version  # le noyau réécrit la version dans ces 4 derniers octets
assert (len(patch) + len(CONFIG)) % 252  # le chargeur du noyau gère mal un dernier bloc vide
sortie = bytearray(fw[:POS]) + patch + fin
struct.pack_into("<H", sortie, 0x14, len(patch))
open(SORTIE, "wb").write(sortie)
print(f"{SORTIE} : {len(sortie)} octets, correctif {LONG} -> {len(patch)}")
