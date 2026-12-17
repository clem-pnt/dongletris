"""Exécute le firmware construit dans un émulateur MIPS, sans toucher à la clé.
Usage : emuler.py build mem.bin
mem.bin : image mémoire de la puce (0x80000000 à 0x80140000), non fournie. Les vraies
fonctions de ROM tournent (minuteurs, horloge, interruptions) ; seuls l'envoi
d'événements et le journal sont simulés."""
import ctypes, random, struct, subprocess, sys
from unicorn import *
from unicorn.mips_const import *

rep, rom = sys.argv[1], open(sys.argv[2], "rb").read()
BASE, SLOT, REALTEK = 0x8010A000, 0x80120F10, 0x8010D891
EVT, JOURNAL, ROUE = 0x8001D070, 0x80074FA8, 0x8012164A
TACHE, RETOUR = 0x800762F4, 0x80001000
PILE, PILE2, CMD, STATUT, REPONSE = 0x80132000, 0x80131000, 0x80132800, 0x80132A00, 0x80132A10

def charger(f):
    b = open(f, "rb").read()
    assert b[:8] == b"Realtech" and b[-4:] == bytes.fromhex("5104fd77")
    n = struct.unpack_from("<H", b, 12)[0]
    i = struct.unpack_from(f"<{n}H", b, 14).index(2)
    l = struct.unpack_from(f"<{n}H", b, 14 + 2 * n)[i]
    o = struct.unpack_from(f"<{n}I", b, 14 + 4 * n)[i]
    return b, b[o:o + l - 4] + b[8:12] + bytes.fromhex("55ab23870000")
orig, p0 = charger("/lib/firmware/rtl_bt/rtl8761bu_fw.bin")
neuf, p1 = charger(rep + "/rtl8761bu_fw.bin")
assert [i for i in range(30210) if p0[i] != p1[i] and not 0x4306 <= i < 0x4310] == []
assert orig[:0x14] == neuf[:0x14] and orig[0x16:0x3780] == neuf[0x16:0x3780] and orig[-72:] == neuf[-72:]
assert rom[0x10A000:0x10A000 + 30200] == p0[:30200], "mem.bin ne correspond pas à ce firmware"
sym = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.run(["nm", rep + "/image.elf"],
       capture_output=True, text=True).stdout.splitlines()}
DEB, FIN, SONNERIE = sym["entree"], sym["fin"], sym["sonnerie"]
BSS = sym["origine"]  # début de nos variables, voir puce/lien.ld
print(f"chargement : {len(p1)} octets, {len(p1)//252+1} blocs ; RAM jusqu'à {FIN:#x} (limite 0x80113fff)")

mu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
mu.ctl_set_cpu_model(UC_CPU_MIPS32_24KF)
mu.ctl_set_tlb_mode(UC_TLB_VIRTUAL)
mu.mem_map(0x80000000, 0x140000)
mu.mem_write(0x80000000, rom)
# Unicorn échoue sur un accès mémoire dans l'instruction qui suit un jal/jalx MIPS16.
# Pour les fonctions de ROM utilisées, cet accès est fait ici juste avant le saut.
XR = [UC_MIPS_REG_16, UC_MIPS_REG_17] + [UC_MIPS_REG_2 + i for i in range(6)]
def acces(u, pc, w):
    op, x, y, i5, i8 = w >> 11, w >> 8 & 7, w >> 5 & 7, w & 31, w & 255
    sp = u.reg_read(UC_MIPS_REG_SP)
    if op in (0x1A, 0x12): ad, r, n, st_ = sp + i8 * 4, XR[x], 4, op == 0x1A
    elif op == 0x16: ad, r, n, st_ = (pc & ~3) + i8 * 4, XR[x], 4, False
    else:
        n = {0x1B: 4, 0x19: 2, 0x18: 1, 0x13: 4, 0x15: 2, 0x14: 1}[op]
        ad, r, st_ = u.reg_read(XR[x]) + i5 * n, XR[y], op in (0x1B, 0x19, 0x18)
    ad &= 0xFFFFFFFF
    if st_: u.mem_write(ad, (u.reg_read(r) & 0xFFFFFFFF).to_bytes(4, "little")[:n])
    else: u.reg_write(r, int.from_bytes(u.mem_read(ad, n), "little"))
reportes = {}
for zone in ((0x80009A00, 0x80009B90), (0x80076050, 0x80076644)):
    a = zone[0]
    while a < zone[1]:
        w, = struct.unpack_from("<H", rom, a - 0x80000000)
        if w >> 11 == 3:
            d, = struct.unpack_from("<H", rom, a + 4 - 0x80000000)
            if d >> 11 in (0x1A, 0x12, 0x16, 0x1B, 0x19, 0x18, 0x13, 0x15, 0x14):
                reportes[a] = d
                mu.mem_write(a + 4, struct.pack("<H", 0x6500))
        a += 4 if w >> 11 in (3, 30) else 2
mu.mem_write(DEB, b"\xA5" * (0x80113F00 - DEB))     # RAM non initialisée
mu.mem_write(BASE, p1)
mu.mem_map(0xB6001000, 0x1000)
mu.mem_write(EVT, struct.pack("<HH", 0xE820, 0x6500))
mu.mem_write(JOURNAL, struct.pack("<HH", 0xE820, 0x6500))
SAUVES = [UC_MIPS_REG_16 + i for i in range(8)] + [UC_MIPS_REG_30]
evts, mauvais, rom_vues, sonnes = [], [], set(), []
st = {"n": 0, "pile": PILE, "pile_base": PILE, "irq": 1, "coupe": 0, "pire_coupe": 0, "hasard": 0, "saut": False}
R = mu.reg_read
def code(u, a, n, _):
    st["n"] += 1; st["pc"] = a
    if a == EVT or a == JOURNAL:
        if a == JOURNAL: mauvais.append(("erreur signalée par la ROM", hex(R(UC_MIPS_REG_7))))
        else: evts.append((R(UC_MIPS_REG_4), bytes(u.mem_read(R(UC_MIPS_REG_5) & 0xFFFFFFFF, R(UC_MIPS_REG_6)))))
        for r in (2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25):
            u.reg_write(UC_MIPS_REG_0 + r, 0xDEAD0000 + r)
    if a == SONNERIE: sonnes.append([lire32(sym["minuteurs"] + 4 * q) for q in range(5)].index(R(UC_MIPS_REG_4) & 0xFFFFFFFF))
    if a in reportes: acces(u, a, reportes[a])
    if a < BASE: rom_vues.add(a & ~0xFF)
    # durée avec interruptions coupées
    if a == 0x80009114: st["irq"], st["coupe"] = 0, 0
    if a == 0x80009120:
        if R(UC_MIPS_REG_4) & 1: st["irq"] = 1
    if not st["irq"]:
        st["coupe"] += 1; st["pire_coupe"] = max(st["pire_coupe"], st["coupe"])
    w = struct.unpack("<H", u.mem_read(a, 2))[0] if n == 2 else 0
    st["saut"] = n == 4 or (n == 2 and w & 0xF81F == 0xE800) or (n == 2 and w & 0xF800 == 0x1800)
def ecrit(u, t, a, n, v, _):
    a &= 0xFFFFFFFF
    if st["pile_base"] - 0x800 <= a < st["pile_base"] + 0x40: st["pile"] = min(st["pile"], a); return
    if a == 0xB6001084 and v == 5 and n == 2 and not st["irq"]: st["hasard"] += 1; return
    pc = st["pc"]  # lire PC ici dérègle Unicorn dans les instructions suivant un saut
    if DEB <= pc < FIN and not (BSS & ~63 <= a < FIN or a in (SLOT, 0x8012AEB0, 0x8012AEBC) or 0x80133000 <= a < 0x80134000 or a < 0x80132A14 and a >= STATUT):
        mauvais.append(("écriture", hex(pc), hex(a)))
mu.hook_add(UC_HOOK_CODE, code)
mu.hook_add(UC_HOOK_MEM_WRITE, ecrit)
lire32 = lambda a: struct.unpack("<I", mu.mem_read(a, 4))[0]
fini = lambda: R(UC_MIPS_REG_PC) & ~1 == RETOUR
def prepare(args, pile):
    for i, v in enumerate(args): mu.reg_write(UC_MIPS_REG_4 + i, v)
    mu.reg_write(UC_MIPS_REG_SP, pile); mu.reg_write(UC_MIPS_REG_31, RETOUR | 1)
    st["pile_base"] = pile
def appeler(f, *args, pile=PILE):
    for i, r in enumerate(SAUVES): mu.reg_write(r, 0x1000 + i)
    prepare(args, pile); st["pile"] = pile; st["n"] = 0
    mu.emu_start(f, RETOUR, count=3000000)
    assert fini() and R(UC_MIPS_REG_SP) == pile and st["irq"] == 1
    assert [R(r) for r in SAUVES] == [0x1000 + i for i in range(9)]
    return R(UC_MIPS_REG_2)
# la puce tourne avec les interruptions permises
prepare((0x10000001,), PILE); mu.emu_start(0x80009120, RETOUR, count=10); assert fini()

# 1. installation, deux fois de suite
for _ in range(2):
    mu.mem_write(PILE, struct.pack("<10I", *[0] * 7, 0x51515151, 0x52525252, RETOUR | 1))
    prepare((), PILE)
    mu.emu_start(0x8010E306 | 1, RETOUR, count=5000)
    assert fini() and R(UC_MIPS_REG_16) == 0x51515151 and R(UC_MIPS_REG_17) == 0x52525252 and R(UC_MIPS_REG_SP) == PILE + 40
crochet = lire32(SLOT); assert crochet == sym["crochet"] | 1
t3, t4 = lire32(0x8012AEB0), lire32(0x8012AEBC)
assert (t3, t4) == (sym["crochet3"] | 1, sym["crochet4"] | 1)
assert (lire32(sym["origine3"]), lire32(sym["origine4"])) == (0x8002F519, 0x8010DAA5)
print("installation : ok, rejouable")

ref = ctypes.CDLL("./" + rep + "/ref.so"); ref.tb_init()
g = lambda n: ctypes.c_uint32.in_dll(ref, n)
PAQUETS, TAILLES = ((ctypes.c_uint8 * 240) * 64).in_dll(ref, "ref_paquets"), (ctypes.c_uint32 * 64).in_dll(ref, "ref_tailles")
REF_MS = (ctypes.c_uint32 * 5).in_dll(ref, "ref_ms")
def ref_fait(f, *a):
    n = g("ref_nb").value; f(*a); m = g("ref_nb").value; assert m - n < 64
    return [bytes(PAQUETS[i & 63][:TAILLES[i & 63]]) for i in range(n, m)]
def horloge(v):
    g("ref_horloge").value = v
    mu.mem_write(0xB6001086, struct.pack("<I", v))
dernier = None
def verifier(att):
    """Les paquets de la puce doivent être ceux du moteur compilé sur PC, à l'octet près."""
    global dernier
    recu = [e for c, e in evts]; assert recu == att, (recu, att)
    assert all(c == 0xFF for c, e in evts)
    if recu: dernier = recu[-1]
    for q in range(5):
        t = minuteur(q); m = REF_MS[q]
        # un minuteur relancé repart de son délai ; sinon il s'écoule
        if (t is None) != (m == 0): raise AssertionError((q, t, m))
    return recu
def minuteur(q):
    """Temps restant en ms dans la table de la ROM, None si arrêté."""
    ident = struct.unpack("<i", mu.mem_read(sym["minuteurs"] + 4 * q, 4))[0]
    if ident == -1: return None
    for i in range(64):
        e = 0x8012B020 + 28 * i
        if lire32(e + 12) == SONNERIE | 1 and mu.mem_read(e + 7, 1)[0] == 2 and ident in (i, e, lire32(e)): return lire32(e + 8) * 10
    return None
pire, piles = {}, {}
def mesurer(nom, n=None): pire[nom] = max(pire.get(nom, 0), n or st["n"]); piles[nom] = max(piles.get(nom, 0), PILE - st["pile"])
def ecrire_cmd(op, par):
    mu.mem_write(CMD, struct.pack("<HB", op, len(par)) + par); mu.mem_write(STATUT, b"\xEE" * 0x14)
def commande(op, par):
    evts.clear(); ecrire_cmd(op, par)
    assert appeler(crochet, CMD, STATUT, REPONSE) == 0
    assert mu.mem_read(STATUT, 1) == b"\x01" and mu.mem_read(REPONSE, 1) == b"\0"
    mesurer("commande")
def pc(op): commande(0xFE22, bytes([op])); return verifier(ref_fait(ref.tb_pc, op))
def centieme():
    """Une avance de la roue : la vraie tâche minuteur de la ROM, 10 ms."""
    c = (struct.unpack("<H", mu.mem_read(ROUE, 2))[0] + 1) & 63
    mu.mem_write(ROUE, struct.pack("<H", c)); evts.clear(); sonnes.clear()
    appeler(TACHE | 1, c)
    att = []
    for q in sonnes: REF_MS[q] = 0; att += ref_fait(ref.tb_echeance, q)
    if sonnes: mesurer("minuteur"); verifier(att)
    return list(sonnes)
# vide la roue des minuteurs Bluetooth du dump : seuls les nôtres nous intéressent
for i in range(64): mu.mem_write(0x8012AF18 + 4 * i, b"\0" * 4)

for op, par in ((0xFE23, b"\x11"), (0xFE22, b""), (0xFE22, b"\x63"), (0xFE22, bytes([6])), (0xFE22, b"\x30"), (0xFE22, b"\x28"), (0xFE22, b"\x11\1")):
    commande(op, par); assert not evts
assert pc(0x10)[0][4] & 32
print("commandes étrangères, invalides ou réservées : ignorées")

for r_ in (4321, 12, 0x01020304):
    commande(0xFE22, b"\x16" + struct.pack("<I", r_)); verifier(ref_fait(ref.tb_record, r_)); assert pc(0x10)[0][12:] == struct.pack("<I", max(r_, 4321))
print("record rendu à la puce : le meilleur est gardé")

# 2. ouverture : durée d'un écran complet, puis délais réels
def calme(n=200):
    for k in range(n):
        if minuteur(3) is None: return k * 10
        centieme()
    raise AssertionError("écran sans fin")
random.seed(3); horloge(7)
pc(0x11); n0 = len(dernier); t = calme(); print(f"écran du menu complet en {t} ms")
BOUCHON, PAQ, MSG, LISTE = 0x80133F00, 0x80133000, 0x80133E00, 0x8012382C + 5208
mu.mem_write(BOUCHON, struct.pack("<HH", 0xE820, 0x6500))  # jr ra
for s_ in ("origine3", "origine4"): mu.mem_write(sym[s_], struct.pack("<I", BOUCHON | 1))
transmis = []
mu.hook_add(UC_HOOK_CODE, lambda u, a, n, _: transmis.append(R(UC_MIPS_REG_4) & 0xFFFFFFFF), begin=BOUCHON, end=BOUCHON)
reg = mu.mem_read(0x80120156, 1)[0]
def ref_souris(p):
    c = (ctypes.c_uint8 * 7)(*p[11:18]); ref.tb_souris(c); return p[:11] + bytes(c)
def souris(paquets, par4=1, msg3=406, msg4=1109, annonce=1):
    """Paquets Low Energy dans la liste de la puce ; les deux tâches reçoivent leur message.
    Renvoie les paquets tels que le PC les recevra."""
    mu.mem_write(0x80120156, bytes([reg & 0xFE | par4])); evts.clear(); transmis.clear(); n = 0
    for i, p in enumerate(paquets):
        mu.mem_write(PAQ + 0x200 * i, p.ljust(260, b"\xCC") + struct.pack("<I", PAQ + 0x200 * (i + 1) if i + 1 < len(paquets) else 0))
    mu.mem_write(LISTE, struct.pack("<II", PAQ if paquets else 0, 0)); mu.mem_write(LISTE + 9, bytes([annonce]))
    for t_, m in ((t3, msg3), (t4, msg4)):
        mu.mem_write(MSG, struct.pack("<IIH", 0, 0, m)); appeler(t_, MSG); n += st["n"]; mesurer("souris", n)
    assert transmis == [MSG, MSG]
    return [bytes(mu.mem_read(PAQ + 0x200 * i, len(p))) for i, p in enumerate(paquets)]
def rapport(b, mol, f=0x20): return struct.pack("<HHHHBH", 0x10 | f << 8, 14, 10, 4, 0x1B, 0x19) + bytes([b, *random.randbytes(4), mol & 255, 0])
def jouer_souris(*lot, par4=1):
    recu = souris([p for p, a in lot], par4); veut = []
    att = ref_fait(lambda: veut.extend(p if autre else ref_souris(p) for p, autre in lot))
    assert recu == veut, (recu, veut)
    return verifier(att)
def clic(b): jouer_souris((rapport(b, 0), 0)); jouer_souris((rapport(0, 0), 0)); [centieme() for _ in range(25)]
clic(1); calme(); assert dernier[5] == 2 and minuteur(0)
pc(0x12); d = []; n = 0
while len(d) < 5:
    n += 1
    if 0 in centieme(): d.append(n); n = 0
    if n == 50: pc(0x12)
print("intervalle entre chutes au niveau 0 :", [x * 10 for x in d[1:]], "ms")
pc(0x12); n = 0
while 2 not in centieme(): n += 1
assert 298 <= n <= 301 and minuteur(0) is None and not any(centieme() for _ in range(300))
x = rapport(1, 1); assert souris([x]) == [x] == [ref_souris(x)]
x = rapport(0, 0); souris([x]); ref_souris(x)
print(f"PC muet : pause et souris rendue après {n * 10 + 10} ms")

# 3. usage au hasard : souris, autres paquets, commandes, temps qui passe
pc(0x11)
autres = [rapport(1, 1, 0x10), struct.pack("<HHHHBHB", 0x2010, 8, 4, 4, 0x1B, 0x2E, 80), struct.pack("<HHHHB", 0x2010, 14, 10, 5, 0x1B) + b"\1" * 9,
          struct.pack("<HHHHB", 0x2010, 14, 10, 4, 0x1D) + b"\1" * 9, struct.pack("<HHHHB", 0x2010, 13, 9, 4, 0x1B) + b"\1" * 8, bytes([0x10, 0x20, 251, 0]) + b"\1" * 251]
rapports = paquets = parties = tics = 0; b = 0; gros = 0; vus = set()
for k in range(5000):
    horloge(random.getrandbits(32))
    if k % 20 == 0: pc(0x12)
    q = random.random()
    if q < .8:
        lot = []
        for _ in range(random.choice((1, 1, 1, 2, 4))):
            if random.random() < .15: lot.append((random.choice(autres), 1)); continue
            if random.random() < .5: b ^= 1 << random.randrange(3)
            lot.append((rapport(b, random.choice((0, 0, 0, 0, 1, -1, -1))), 0)); rapports += 1
        x = jouer_souris(*lot, par4=k & 1)
    elif q < .95: x = pc(random.choice([0x20, 0x21, 0x22, 0x23, 0x24, 0x14]))
    else: x = pc(random.choice([0x15, 0x10, 0x11]))
    if dernier[4] & 1: pc(0x11)
    paquets += len(x); gros = max([gros] + [len(e) for e in x]); vus.add((dernier[5], dernier[4] & 28))
    for _ in range(random.choice((0, 1, 5, 30))): tics += 0 in centieme()
print(f"usage au hasard : {rapports} rapports de souris, {tics} chutes, {paquets}+ paquets identiques au PC, {len(vus)} états vus, plus gros paquet {gros}")
for par4 in (0, 1):     # mauvais message, ou liste pas encore annoncée : rien n'est lu
    p = rapport(7, 1); assert souris([p], par4, 400, 1106) == [p] and souris([p], par4, annonce=0) == [p] and not evts

# 3 bis. lignes complétées : même grille truquée des deux côtés (éclair, bonus, sons)
OFFS = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.run(["nm", rep + "/ref.so"], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
ETAT = ctypes.cast(ref.tb_init, ctypes.c_void_p).value - OFFS["tb_init"] + OFFS["jeu"]
TAILLE = 4 * ((4 + 4 + 2 + 2 + 6 + 2 + 3 + 100 + 3) // 4)
assert ctypes.string_at(ETAT, TAILLE) == bytes(mu.mem_read(sym["jeu"], TAILLE))
pc(0x11); calme(); pc(0x20); calme(); sons_vus = set()
for h_ in (4, 4, 4, 1, 2, 4, 3):
    for _ in range(25): centieme()
    pc(0x12); z = bytearray(ctypes.string_at(ETAT, TAILLE))
    z[13], z[14], z[18], z[19] = 0, 1, 7, 0  # pièce I debout, colonne 9 (voir tb_etat)
    z[23:123] = bytes(100)
    for y in range(20 - h_, 20): z[23 + y * 5:28 + y * 5] = b"\x11" * 4 + b"\x01"
    ctypes.memmove(ETAT, bytes(z), TAILLE); mu.mem_write(sym["jeu"], bytes(z))
    l0 = struct.unpack_from("<H", z, 8)[0]; pc(0x24)
    for _ in range(130): centieme()
    assert struct.unpack("<H", mu.mem_read(sym["jeu"] + 8, 2))[0] == l0 + h_
    pc(0x12)
print("lignes complétées, bonus et éclats : identiques au PC")
assert st["hasard"] > 1000; print("générateur de hasard matériel :", st["hasard"], "lectures")

# 4. interruptions à un instant quelconque : un minuteur pendant une commande, et l'inverse
def mode():
    pc_ = R(UC_MIPS_REG_PC) & ~1
    return 0 if 0x80009100 <= pc_ < 0x80009160 else 1
def interrompre(f1, a1, f2, a2, duree):
    for i, r in enumerate(SAUVES): mu.reg_write(r, 0x1000 + i)
    evts.clear(); prepare(a1, PILE); st["n"] = 0
    mu.emu_start(f1, RETOUR, count=random.randrange(1, duree))
    while not fini() and (not st["irq"] or st["saut"]): mu.emu_start(R(UC_MIPS_REG_PC) | mode(), RETOUR, count=1)
    if fini(): return None
    devance = not st["entame"]
    ctx, pc_, m = mu.context_save(), R(UC_MIPS_REG_PC), mode()
    prepare(a2, PILE2); mu.emu_start(f2, RETOUR, count=3000000); assert fini()
    mu.context_restore(ctx); st["pile_base"] = PILE
    mu.emu_start(pc_ & ~1 | m, RETOUR, count=3000000)
    assert fini() and [R(r) for r in SAUVES] == [0x1000 + i for i in range(9)]
    return devance
def entame(u, t, a, n, v, _): st["entame"] = True  # la demande est déposée, interruptions coupées
mu.hook_add(UC_HOOK_MEM_WRITE, entame, begin=sym["occupe"], end=sym["occupe"])
pc(0x11); calme(); clic(1); calme(); croises = devances = 0
ids = lambda q: struct.unpack("<i", mu.mem_read(sym["minuteurs"] + 4 * q, 4))[0]
for k in range(2500):
    if k % 30 == 0 or dernier[5] != 2 or dernier[4] & 24:
        pc(0x11); pc(0x20); calme(); 
        for _ in range(60): centieme()
        pc(0x12)
    op, q = random.choice([0x20, 0x21, 0x22, 0x24, 0x10]), random.choice([0, 0, 1])
    ecrire_cmd(0xFE22, bytes([op])); st["entame"] = False
    hook, tac = (crochet, (CMD, STATUT, REPONSE)), (SONNERIE | 1, (ids(q), 0))
    (f1, a1), (f2, a2) = (hook, tac) if k & 1 else (tac, hook)
    dv = interrompre(f1, a1, f2, a2, 12000)
    faire = {"c": lambda: ref.tb_pc(op), "t": lambda: ref.tb_echeance(q)}
    if dv is None: verifier_ordres = ["c" if k & 1 else "t"]
    else:
        croises += 1; verifier_ordres = ["c", "t"] if k & 1 else ["t", "c"]
        if dv: verifier_ordres.reverse(); devances += 1
    att = []
    for o in verifier_ordres: att += ref_fait(faire[o])
    if [e for c, e in evts] != att: mauvais.append(("ordre", k, op, q, dv)); break
    if att: dernier = att[-1]
    for _ in range(3): centieme()
print(f"collisions : {croises} interruptions en plein traitement, aucune perte ni mélange ({devances} où la seconde passe devant)")

# 5. vraie capture de la souris (outils/capture.py), rejouée en pleine partie
import os
stats, prec, t0 = {}, 0, 0
for l in open("capture-souris.txt") if os.path.exists("capture-souris.txt") else ():
    if l[0] == "#":
        titre = l[2:].strip(); t0 = 0; continue
    x = bytes.fromhex(l[8:].split("   ")[0]); t = float(l[:7])
    for _ in range(min(50, int(t * 100) - int(t0 * 100))): centieme()
    t0 = t
    if dernier[5] != 2 or dernier[4] & 24 or not dernier[4] & 4: pc(0x11); pc(0x20)
    pc(0x12); avant = pc(0x10)[0][6]; recu = souris([x]); veut = []
    verifier(ref_fait(lambda: veut.append(ref_souris(x)))); assert recu == veut
    assert recu[0][11] & ~prec == 0 and recu[0][16] == 0
    v = stats.setdefault(titre, [0, 0]); v[0] += 1; prec = x[11]
    v[1] += pc(0x10)[0][6] - avant & 255
for k, v in stats.items(): print(f"capture, {k} : {v[0]} messages -> {v[1]} actions")
assert not mauvais, mauvais[:5]
print("instructions au pire :", pire, f"; interruptions coupées au plus {st['pire_coupe']}")
print("pile au pire (octets) :", piles, "; aucune écriture hors zone")
