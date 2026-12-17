#include "ecran.h"

/* Demandes internes, en plus de celles du PC */
#define D_SOURIS 0x28   /* + 0 à 4, comme P_CLIC_G... mais venant de la souris Bluetooth */
#define D_MINUTEUR 0x30 /* + M_... */
#define D_VUE 0x2F      /* premier rapport de la souris : le menu l'affiche */

static tb_vue jeu; /* record perdu quand la clé est débranchée : le PC le garde */
static u8 session, quitter, actions, joue; /* joue : musique en cours */
static u8 boutons, masque, garde;
static u8 numero, effacer, attend, sale;
static u8 peint; /* dernier écran dessiné */
static u32 radio; /* brassé par l'instant d'arrivée de chaque rapport de la souris */
static u8 file[16], debut, nombre, occupe;

/* La mémoire est à zéro : d'office sur le PC, par installer() sur la puce. */
void tb_init(void)
{
    jeu.e.fini = 1; /* pas de partie en cours */
    ecran_partie();
}

/* ---- envoi ---- */

static void entete(u8 *p, u32 num, u32 plus)
{
    u32 sc = jeu.e.score;
    p[0] = 'T';
    p[1] = 'C';
    p[2] = TB_VERSION;
    p[3] = num;
    p[4] = plus | (quitter ? F_QUITTER : 0) | (jeu.souris ? F_SOURIS : 0) | (jeu.prise ? F_PRISE : 0) |
           (jeu.pause ? F_PAUSE : 0) | (jeu.e.fini ? F_FINI : 0) | (session ? F_SESSION : 0);
    p[5] = jeu.ecran;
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
    p[12] = jeu.record;
    p[13] = jeu.record >> 8;
    p[14] = jeu.record >> 16;
    p[15] = jeu.record >> 24;
    pf_envoyer(p, TB_ETAT);
}

/* Envoie au plus un paquet de dessin, puis attend une image : les tampons de la puce
 * et l'USB (16 octets par ms) ne sont jamais saturés. */
static void peindre(void)
{
    u8 paquet[TB_PAQUET];
    u32 n;
    int encore;
    if (!session || attend || !sale) return;
    if (effacer) {
        effacer = numero = 0;
        ecran_neuf();
    }
    n = ecran_image(&jeu, paquet, TB_ENTETE, TB_PAQUET, &encore);
    sale = encore;
    entete(paquet, numero, 0);
    numero = numero == 255 ? 1 : numero + 1;
    pf_envoyer(paquet, n);
    attend = pf_minuteur(M_ECRAN, TB_IMAGE_MS) != 0;
}

static int chanter(void) { return session && jeu.prise && !jeu.muet && !(jeu.ecran == JEU && (jeu.pause || jeu.e.fini)); }

/* Une mesure à la fois ; le minuteur appelle la suivante. Plus vite à chaque niveau. */
static void orchestre(void)
{
    u32 croche = jeu.ecran == JEU ? (jeu.e.niveau < 10 ? 22 - jeu.e.niveau : 12) : 24;
    joue = chanter();
    if (joue && !pf_minuteur(M_MUSIQUE, croche * 80)) joue = 0;
    if (!joue) croche = 0, pf_minuteur(M_MUSIQUE, 0);
    ecran_musique(croche);
}

static void dessiner(void)
{
    if (joue != chanter()) orchestre();
    if (jeu.ecran != peint) {
        peint = jeu.ecran;
        effacer = 1;
    }
    sale = 1;
    ecran_change();
    peindre();
}

static void redessiner(void)
{
    effacer = 1;
    dessiner();
}

/* ---- partie ---- */

static void bruit(u32 son, u32 ton)
{
    if (jeu.muet < 2) ecran_son(son, ton);
}

static void jouer(u8 op, int rythme)
{
    u8 cmd[3], rot = jeu.e.rot, niveau = jeu.e.niveau, posees = jeu.e.posees;
    int x = jeu.e.x;
    u32 h;
    cmd[0] = op;
    cmd[1] = cmd[2] = 0;
    h = ((pf_hasard() ^ radio) * 0x9E3779B1u) >> 16;
    if (op == TB_NOUVEAU) {
        cmd[1] = h;
        cmd[2] = h >> 8;
        jeu.pause = 0;
        ecran_partie();
        jeu.ecran = JEU;
    }
    else if (jeu.e.alea != h) jeu.e.alea ^= h; /* jamais nul : le tirage s'y bloquerait */
    tb_commande(&jeu.e, cmd, 3, 0);
    if (jeu.e.score > jeu.record) jeu.record = jeu.e.score;
    if (op == TB_NOUVEAU) bruit(SON_NIVEAU, 0);
    else if (jeu.e.fini) bruit(SON_PERDU, 0);
    else if (jeu.e.posees == posees) {
        if (jeu.e.x != x || jeu.e.rot != rot) bruit(SON_BOUGE, jeu.e.rot != rot ? 7 : 0);
    } else if (!jeu.e.pleines) bruit(SON_POSE, 0);
    else if (jeu.e.combo && jeu.e.chaine) bruit(SON_TETRIS, jeu.e.chaine > 1 ? 3 : 0);
    else if (jeu.e.niveau != niveau) bruit(SON_NIVEAU, 0);
    else bruit(SON_LIGNE, jeu.e.combo < 10 ? jeu.e.combo * 2 - 2 : 18); /* le combo monte */
    if (jeu.e.pleines) ecran_lignes(&jeu.e);
    if (jeu.e.fini) {
        pf_minuteur(M_TIC, 0);
        /* les clics lancés juste avant la défaite ne doivent pas quitter l'écran */
        garde = pf_minuteur(M_GARDE, 500) != 0;
    } else if (rythme) { /* relance la chute automatique */
        pf_minuteur(M_TIC, jeu.e.niveau < 11 ? 800 - jeu.e.niveau * 65u : 80);
    }
    dessiner();
}

static void suspendre(void)
{
    pf_minuteur(M_TIC, 0);
    if (jeu.ecran == JEU && !jeu.e.fini) jeu.pause = 1;
}

static void lacher(void)
{
    jeu.prise = 0;
    suspendre();
    dessiner();
}

static void fermer(void)
{
    session = jeu.prise = sale = joue = 0;
    pf_minuteur(M_MUSIQUE, 0);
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

static void action(u32 e, int bluetooth)
{
    int suite;
    if (!session) return;
    if (!jeu.prise) {
        /* souris rendue au PC : un clic dans la fenêtre la reprend, sans rien jouer */
        if (bluetooth || e > 2) return;
        jeu.prise = 1;
        dessiner();
        return;
    }
    suite = e >= 2 ? geste() : 0;
    if (e >= 3 && suite) return;
    if (bluetooth) actions++;

    if (jeu.ecran == AIDE) {
        if (e <= 2) jeu.ecran = MENU;
    } else if (jeu.ecran == MENU) {
        if (e >= 3) {
            jeu.choix = e == 4 ? (jeu.choix == 5 ? 0 : jeu.choix + 1) : jeu.choix ? jeu.choix - 1 : 5;
            bruit(SON_BOUGE, 0);
        }
        else if (jeu.choix == 0) {
            jouer(TB_NOUVEAU, 1);
            return;
        } else if (jeu.choix == 1) jeu.ecran = AIDE;
        else if (jeu.choix == 2) {
            jeu.muet = jeu.muet == 2 ? 0 : jeu.muet + 1;
            bruit(SON_NIVEAU, 0);
        } else if (jeu.choix == 3) {
            jeu.annonce ^= 1;
            bruit(SON_NIVEAU, 0);
        } else if (jeu.choix == 4) jeu.prise = 0;
        else {
            quitter = 1;
            fermer();
            envoyer_etat();
            return;
        }
    } else if (jeu.e.fini || jeu.pause) {
        if (e == 3) {
            jeu.pause = 0;
            jouer(jeu.e.fini ? TB_NOUVEAU : TB_LIRE, 1);
            return;
        }
        if (e == 2 && !(jeu.e.fini && suite)) jeu.ecran = MENU, jeu.choix = 0;
        if (e == 1 && jeu.pause && !jeu.e.fini) jeu.prise = 0;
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
        if (jeu.ecran == JEU && !jeu.pause && !jeu.e.fini) jouer(TB_TIC, 1);
    } else if (op == D_MINUTEUR + M_GARDE) {
        garde = 0;
    } else if (op == D_MINUTEUR + M_SESSION) {
        fermer();
    } else if (op == D_MINUTEUR + M_ECRAN) {
        attend = 0;
        peindre();
    } else if (op == D_MINUTEUR + M_MUSIQUE) {
        orchestre();
        dessiner();
    } else if (op == P_ETAT) {
        envoyer_etat();
    } else if (op == P_OUVRIR) {
        pf_minuteur(M_TIC, 0);
        session = jeu.prise = 1;
        quitter = jeu.pause = jeu.ecran = jeu.choix = 0;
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
        if (jeu.prise) lacher();
    } else if (op == D_VUE) {
        dessiner();
    } else if (op >= D_SOURIS) {
        action(op - D_SOURIS, 1);
    } else {
        action(op - P_CLIC_G, 0);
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
    if (r > jeu.record) jeu.record = r;
}

void tb_echeance(int quel) { deposer(D_MINUTEUR + quel); }

void tb_souris(u8 *r)
{
    u32 b = r[0], mol = r[5], front = b & ~boutons;
    int pris = jeu.prise;

    radio = radio * 33 + pf_horloge();
    if (!jeu.souris) {
        jeu.souris = 1;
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
