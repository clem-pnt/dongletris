#include "ecran.h"

/* Demandes internes, en plus de celles du PC */
#define D_SOURIS 0x28   /* + 0 à 4, comme P_CLIC_G... mais venant de la souris Bluetooth */
#define D_MINUTEUR 0x30 /* + M_... */
#define D_VUE 0x2F      /* premier rapport de la souris : le menu l'affiche */

static tb_etat etat;
static u32 record; /* perdu quand la clé est débranchée */
static u8 ecran, choix, pause, session, prise, quitter, actions;
static u8 boutons, masque, garde, souris;
static u8 paquet[TB_PAQUET], numero, effacer, attend, sale;
static u8 peint; /* dernier écran dessiné */
static u8 file[16], debut, nombre, occupe;

void tb_init(void)
{
    u8 *p = (u8 *)&etat;
    u32 i;
    for (i = 0; i < sizeof etat; i++) p[i] = 0;
    etat.fini = 1; /* pas de partie en cours */
    record = 0;
    ecran = choix = pause = session = prise = quitter = actions = 0;
    boutons = masque = garde = souris = 0;
    numero = effacer = attend = sale = peint = 0;
    ecran_neuf();
    ecran_partie();
    debut = nombre = occupe = 0;
}

/* ---- envoi ---- */

static void entete(u8 *p, u32 num, u32 plus)
{
    u32 sc = etat.score;
    p[0] = 'T';
    p[1] = 'C';
    p[2] = TB_VERSION;
    p[3] = num;
    p[4] = plus | (quitter ? F_QUITTER : 0) | (souris ? F_SOURIS : 0) | (prise ? F_PRISE : 0) |
           (pause ? F_PAUSE : 0) | (etat.fini ? F_FINI : 0) | (session ? F_SESSION : 0);
    p[5] = ecran;
    p[6] = actions;
    p[7] = 0;
    p[8] = sc;
    p[9] = sc >> 8;
    p[10] = sc >> 16;
    p[11] = sc >> 24;
}

static void envoyer_etat(void)
{
    u8 p[TB_ETAT];
    entete(p, 0, F_ETAT);
    p[12] = record;
    p[13] = record >> 8;
    p[14] = record >> 16;
    p[15] = record >> 24;
    pf_envoyer(p, TB_ETAT);
}

/* Envoie au plus un paquet de dessin, puis attend une image : les tampons de la puce
 * et l'USB (16 octets par ms) ne sont jamais saturés. */
static void peindre(void)
{
    tb_vue v;
    u32 n;
    int encore;
    if (!session || attend || !sale) return;
    v.e = &etat;
    v.record = record;
    v.ecran = ecran;
    v.choix = choix;
    v.pause = pause;
    v.prise = prise;
    v.souris = souris;
    if (effacer) {
        effacer = numero = 0;
        ecran_neuf();
    }
    n = ecran_image(&v, paquet, TB_ENTETE, TB_PAQUET, &encore);
    sale = encore;
    entete(paquet, numero, 0);
    numero = numero == 255 ? 1 : numero + 1;
    pf_envoyer(paquet, n);
    attend = pf_minuteur(M_ECRAN, TB_IMAGE_MS) != 0;
}

static void dessiner(void)
{
    if (ecran != peint) {
        peint = ecran;
        effacer = 1;
    }
    sale = 1;
    peindre();
}

static void redessiner(void)
{
    effacer = 1;
    dessiner();
}

/* ---- partie ---- */

static void jouer(u8 op, int rythme)
{
    u8 cmd[3];
    u32 h;
    cmd[0] = op;
    cmd[1] = cmd[2] = 0;
    if (op == TB_NOUVEAU) {
        h = pf_horloge() * 0x9E3779B1u; /* étale les bits du compteur */
        cmd[1] = h >> 16;
        cmd[2] = h >> 24;
        pause = 0;
        ecran_partie();
        ecran = JEU;
    }
    tb_commande(&etat, cmd, 3, 0);
    if (etat.score > record) record = etat.score;
    if (etat.pleines) ecran_lignes(etat.pleines);
    if (etat.fini) {
        pf_minuteur(M_TIC, 0);
        /* les clics lancés juste avant la défaite ne doivent pas quitter l'écran */
        garde = pf_minuteur(M_GARDE, 500) != 0;
    } else if (rythme) { /* relance la chute automatique */
        pf_minuteur(M_TIC, etat.niveau < 11 ? 800 - etat.niveau * 65u : 80);
    }
    dessiner();
}

static void suspendre(void)
{
    pf_minuteur(M_TIC, 0);
    if (ecran == JEU && !etat.fini) pause = 1;
}

static void lacher(void)
{
    prise = 0;
    suspendre();
    dessiner();
}

static void fermer(void)
{
    session = prise = sale = 0;
    suspendre();
}

/* Les crans rapprochés forment un seul geste, et un cran parti en appuyant sur la
 * molette ne compte pas. Renvoie 1 si un geste était déjà en cours. */
static int geste(void)
{
    int avant = garde;
    garde = pf_minuteur(M_GARDE, 200) != 0;
    return avant;
}

static void entree(u32 e, int bluetooth)
{
    int suite;
    if (!session) return;
    if (!prise) {
        /* souris rendue au PC : un clic dans la fenêtre la reprend, sans rien jouer */
        if (bluetooth || e > 2) return;
        prise = 1;
        dessiner();
        return;
    }
    suite = e >= 2 ? geste() : 0;
    if (e >= 3 && suite) return;
    if (bluetooth) actions++;

    if (ecran == AIDE) {
        if (e <= 2) ecran = MENU;
    } else if (ecran == MENU) {
        if (e == 3) choix = (choix - 1) & 3;
        else if (e == 4) choix = (choix + 1) & 3;
        else if (choix == 0) {
            jouer(TB_NOUVEAU, 1);
            return;
        } else if (choix == 1) ecran = AIDE;
        else if (choix == 2) prise = 0;
        else {
            quitter = 1;
            fermer();
            envoyer_etat();
            return;
        }
    } else if (etat.fini || pause) {
        if (e == 3) {
            pause = 0;
            jouer(etat.fini ? TB_NOUVEAU : TB_LIRE, 1);
            return;
        }
        if (e == 2 && !(etat.fini && suite)) ecran = MENU, choix = 0;
        if (e == 1 && pause && !etat.fini) prise = 0;
    } else if (e == 3) {
        suspendre();
    } else {
        jouer(e == 0 ? TB_GAUCHE : e == 1 ? TB_DROITE : e == 2 ? TB_TOURNE : TB_CHUTE, 0);
        return;
    }
    dessiner();
}

/* ---- demandes ---- */

static void executer(u8 op)
{
    if (op == D_MINUTEUR + M_TIC) {
        if (ecran == JEU && !pause && !etat.fini) jouer(TB_TIC, 1);
    } else if (op == D_MINUTEUR + M_GARDE) {
        garde = 0;
    } else if (op == D_MINUTEUR + M_SESSION) {
        fermer();
    } else if (op == D_MINUTEUR + M_ECRAN) {
        attend = 0;
        peindre();
    } else if (op == P_ETAT) {
        envoyer_etat();
    } else if (op == P_OUVRIR) {
        pf_minuteur(M_TIC, 0);
        session = prise = 1;
        quitter = pause = ecran = choix = 0;
        pf_minuteur(M_SESSION, TB_SESSION_MS);
        redessiner();
    } else if (op == P_PRESENT) {
        if (!quitter) {
            pf_minuteur(M_SESSION, TB_SESSION_MS);
            if (!session) { /* le PC s'était figé : la partie est en pause, souris libre */
                session = 1;
                redessiner();
            }
        }
        envoyer_etat();
    } else if (op == P_FERMER) {
        pf_minuteur(M_SESSION, 0);
        fermer();
    } else if (op == P_REDESSINE) {
        redessiner();
    } else if (op == P_LACHER) {
        if (prise) lacher();
    } else if (op == D_VUE) {
        dessiner();
    } else if (op >= D_SOURIS) {
        entree(op - D_SOURIS, 1);
    } else {
        entree(op - P_CLIC_G, 0);
    }
}

/* Les demandes peuvent venir de deux tâches. La première arrivée traite toute la file ;
 * l'autre ne fait que déposer la sienne. Interruptions coupées très peu. */
static void deposer(u8 op)
{
    u32 v = pf_verrouiller();
    if (nombre < sizeof file) {
        file[(debut + nombre) & 15] = op;
        nombre++;
    }
    if (occupe) {
        pf_deverrouiller(v);
        return;
    }
    occupe = 1;
    while (nombre) {
        op = file[debut];
        debut = (debut + 1) & 15;
        nombre--;
        pf_deverrouiller(v);
        executer(op);
        v = pf_verrouiller();
    }
    occupe = 0;
    pf_deverrouiller(v);
}

void tb_pc(u8 op)
{
    if ((op >= P_ETAT && op <= P_LACHER) || (op >= P_CLIC_G && op <= P_BAS)) deposer(op);
}

/* Avant P_OUVRIR : le menu l'affichera en s'ouvrant. */
void tb_record(u32 r)
{
    if (r > record) record = r;
}

void tb_echeance(int quel) { deposer(D_MINUTEUR + quel); }

void tb_souris(u8 *r)
{
    u32 b = r[0], mol = r[5], front = b & ~boutons;
    int pris = prise;

    if (!souris) {
        souris = 1;
        deposer(D_VUE);
    }
    boutons = b;
    masque &= b;
    /* Un bouton enfoncé pendant que le jeu tient la souris reste caché au PC jusqu'à
     * son relâchement, même si la souris est rendue entre-temps. */
    if (pris) masque |= front;
    r[0] = b & ~masque;
    if (pris || garde) r[5] = 0;
    if (!pris) return;
    if (front & 1) deposer(D_SOURIS + 0);
    if (front & 2) deposer(D_SOURIS + 1);
    if (front & 4) deposer(D_SOURIS + 2);
    if (mol) deposer(D_SOURIS + (mol & 0x80 ? 4 : 3));
}
