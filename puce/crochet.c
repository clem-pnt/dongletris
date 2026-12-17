/* Branche Tetris sur la puce : commandes constructeur, minuteur, horloge.
 * Adresses valables uniquement pour le firmware 0xdfc6d922.
 * Bit 0 à 1 = fonction MIPS16, à 0 = fonction MIPS32. */
#include "moteur.h"

#define OPCODE 0xFE22 /* OGF 0x3F, OCF 0x222 : inconnu de Realtek */
typedef u32 (*gestionnaire)(u8 *cmd, u8 *statut, u8 *reponse);
typedef void (*rappel)(int minuteur, u32 arg);
#define POINTEUR (*(volatile gestionnaire *)0x80120f10)

#define rom_evenement    ((void (*)(u32 code, const u8 *donnees, u32 taille))0x8001d071)
#define rom_min_creer    ((u32 (*)(u32 periodique, volatile int *minuteur, rappel f, u32 arg, u32 zero))0x80009b1d)
#define rom_min_demarrer ((u32 (*)(int minuteur, u32 ms))0x80009a6d)
#define rom_min_arreter  ((u32 (*)(int minuteur))0x80009a31)
#define rom_horloge      ((u32 (*)(void))0x800096ad)
/* Registre choisi par le premier (1 : horloge, 5 : hasard), lu dans les deux autres. */
#define CHOIX (*(volatile u16 *)0xb6001084)
#define LU_BAS (*(volatile u16 *)0xb6001086)
#define LU_HAUT (*(volatile u16 *)0xb6001088)

#define rom_irq_couper   ((u32 (*)(void))0x80009104)
#define rom_irq_remettre ((void (*)(u32 avant))0x80009120)

/* Table des tâches de la puce : relue à chaque msg_rom, tâches jamais préemptées. */
typedef struct { u32 a, b; u16 type; } msg_rom;
typedef void (*tache)(msg_rom *m);
#define TACHE3 (*(volatile tache *)0x8012aeb0)
#define TACHE4 (*(volatile tache *)0x8012aebc)
#define LE_TETE    (*(u8 *volatile *)(0x8012382c + 5208)) /* paquets Low Energy reçus */
#define LE_ANNONCE (*(volatile u8 *)(0x8012382c + 5217))
#define PAR_TACHE4 (*(volatile u8 *)(0x80120070 + 230) & 1)

/* Gardés si le firmware repasse par installer() : voir lien.ld. */
#define GARDE __attribute__((section(".garde")))
static GARDE tache origine3, origine4;
static GARDE gestionnaire origine;
extern u32 zero_debut[], fin[];
static volatile int minuteurs[M_NB]; /* -1 : pas encore créé */

u32 pf_horloge(void) { return rom_horloge(); }
u32 pf_adresse(void) { return *(volatile u32 *)0x80120470; } /* 4 derniers octets de l'adresse Bluetooth */
u32 pf_hasard(void) /* comme la commande LE Rand de la ROM */
{
    u32 v = rom_irq_couper(), h;
    CHOIX = 5;
    h = LU_BAS;
    h |= (u32)LU_HAUT << 16;
    rom_irq_remettre(v);
    return h;
}
u32 pf_verrouiller(void) { return rom_irq_couper(); }
void pf_deverrouiller(u32 avant) { rom_irq_remettre(avant); }
void pf_envoyer(const u8 *p, u32 taille) { rom_evenement(0xFF, p, taille); }

static void sonnerie(int m, u32 arg)
{
    int i;
    (void)arg;
    for (i = 0; i < M_NB; i++)
        if (m == minuteurs[i]) tb_echeance(i);
}

int pf_minuteur(int quel, u32 ms)
{
    volatile int *m = &minuteurs[quel];
    if (!ms) {
        if (*m != -1) rom_min_arreter(*m);
        return 1;
    }
    if (*m == -1) rom_min_creer(0, m, sonnerie, 0, 0);
    if (*m == -1) return 0;
    rom_min_demarrer(*m, ms);
    return 1;
}

/* Cherche les rapports de la souris parmi les paquets déchiffrés qui partent vers le
 * PC : notification ATT (0x1B, canal 4) de 7 octets exactement. */
static void lire_paquets(void)
{
    u8 *p = LE_ANNONCE ? LE_TETE : 0;
    u32 n;
    for (n = 0; p && n < 64; n++) {
        if ((p[1] & 0x30) != 0x10 && p[2] == 14 && !p[3] && p[4] == 10 && !p[5] &&
            p[6] == 4 && !p[7] && p[8] == 0x1B)
            tb_souris(p + 11);
        p = (u8 *)(p[260] | p[261] << 8 | p[262] << 16 | (u32)p[263] << 24);
    }
}

/* Selon un réglage de la puce, les paquets partent de la tâche 3 ou de la 4. */
static void crochet3(msg_rom *m)
{
    if (m->type == 406 && !PAR_TACHE4) lire_paquets();
    origine3(m);
}
static void crochet4(msg_rom *m)
{
    if (m->type == 1109 && PAR_TACHE4) lire_paquets();
    origine4(m);
}

/* cmd : opcode sur 2 octets, taille, paramètres. Le gestionnaire d'origine est
 * toujours appelé : c'est lui qui laisse la puce clore la commande (statut
 * "inconnue"). L'écran du jeu part dans des événements 0xFF. */
static u32 crochet(u8 *cmd, u8 *statut, u8 *reponse)
{
    if ((cmd[0] | cmd[1] << 8) == OPCODE && cmd[2] == 1)
        tb_pc(cmd[3]);
    else if ((cmd[0] | cmd[1] << 8) == OPCODE && cmd[2] == 5 && cmd[3] == P_RECORD)
        tb_record(cmd[4] | cmd[5] << 8 | cmd[6] << 16 | (u32)cmd[7] << 24);
    return origine(cmd, statut, reponse);
}

__attribute__((externally_visible)) void installer(void)
{
    int i;
    u32 *p;
    for (p = zero_debut; p < fin; p++) *p = 0;
    tb_init();
    for (i = 0; i < M_NB; i++) minuteurs[i] = -1;
    if (TACHE3 && TACHE3 != crochet3) {
        origine3 = TACHE3;
        TACHE3 = crochet3;
    }
    if (TACHE4 && TACHE4 != crochet4) {
        origine4 = TACHE4;
        TACHE4 = crochet4;
    }
    /* Déjà installé : ne pas s'enregistrer soi-même comme origine. */
    if (POINTEUR == crochet) return;
    origine = POINTEUR;
    POINTEUR = crochet;
}
