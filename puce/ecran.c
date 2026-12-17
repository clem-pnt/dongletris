#include "ecran.h"

enum { VIDE_A, VIDE_B, BLOC, FANTOME, ECLAT, PETIT };                               /* motifs */
enum { FOND1 = 7, FOND2, PANNEAU, TEXTE, BLANC, ENCRE, GRIS };               /* couleurs */
#define CENTRE 0x40
#define GRAS 0x80
#define GX 14 /* coin de la grille */
#define GY 8

/* Tout l'habillage : palette (pièces I J L O S T Z d'abord) et motifs. */
static const u8 style[] = {
    O_PALETTE, 14, 41, 204, 230, 64, 120, 255, 255, 145, 46, 255, 209, 56, 77, 212, 97, 179, 102, 242, 247, 71, 87,
    26, 23, 48, 8, 8, 16, 13, 12, 23, 226, 228, 243, 255, 255, 255, 18, 18, 30, 140, 143, 170,
    O_MOTIF, VIDE_A, 20, O_RECT, 0, 0, 32, 32, 0, PANNEAU, 0, 0, 255, O_RECT, 1, 1, 30, 30, 4, BLANC, 0, 0, 9,
    O_MOTIF, VIDE_B, 20, O_RECT, 0, 0, 32, 32, 0, PANNEAU, 0, 0, 255, O_RECT, 1, 1, 30, 30, 4, BLANC, 0, 0, 17,
    O_MOTIF, BLOC, 30, O_RECT, 1, 1, 30, 30, 6, O_CUR, 256 - 52, 256 - 60, 255, O_RECT, 1, 1, 30, 26, 6, O_CUR, 46, 256 - 18, 255,
    O_RECT, 5, 4, 22, 6, 3, BLANC, 0, 0, 90,
    O_MOTIF, FANTOME, 20, O_RECT, 3, 3, 26, 26, 5, O_CUR, 0, 0, 42, O_CADRE, 3, 3, 26, 26, 5, O_CUR, 0, 170, 2,
    O_MOTIF, ECLAT, 10, O_RECT, 0, 0, 6, 6, 2, O_CUR, 50, 0, 230,
    O_MOTIF, PETIT, 20, O_RECT, 0, 0, 19, 19, 5, O_CUR, 256 - 30, 256 - 50, 255, O_RECT, 0, 0, 19, 15, 5, O_CUR, 46, 0, 255,
};

/* Tous les textes bout à bout : on les désigne par leur numéro, une adresse prendrait 4 octets. */
enum {
    T_RIEN, T_CLIC_GD, T_CLIC_M, T_BAS, T_HAUT, T_BOUGER, T_TOURNER, T_CHUTE, T_PAUSE, 
    T_CLIC_D, T_REPRENDRE, T_MENU, T_RENDRE, T_REJOUER, T_RECORD, T_SCORE, T_LIGNES, T_NIVEAU, 
    T_SUIVANTE, T_JOUER, T_COMMANDES, T_SON, T_ANNONCE, T_RENDRE2, T_QUITTER, T_SON1, T_SON2, T_OUI, T_NOM, T_DIFFUSE, T_PUCE, 
    T_LUE, T_PAS_LUE, T_AIDE_MENU, T_GD, T_PRR, T_AIDE1, T_AIDE2, T_AIDE3, T_RETOUR, T_QUATRE, 
    T_COMBO, T_PAUSE2, T_PERDU, T_RENDUE,
};
static const char textes[] =
    "\0"
    "clic gauche / droit\0"
    "clic molette\0"
    "molette bas\0"
    "molette haut\0"
    "bouger\0"
    "tourner\0"
    "chute\0"
    "pause\0"
    "clic droit\0"
    "reprendre\0"
    "menu\0"
    "rendre la souris\0"
    "rejouer\0"
    "Record\0"
    "Score\0"
    "Lignes\0"
    "Niveau\0"
    "Suivante\0"
    "Jouer\0"
    "Commandes\0"
    "Son : tout\0"
    "Annonce radio : non\0"
    "Rendre la souris\0"
    "Quitter\0"
    "Son : bruitages\0"
    "Son : aucun\0"
    "Annonce radio : oui\0"
    " record \0"
    "Nom diffus\xe9" " : \0"
    "Tout est dessin\xe9" " par la puce Bluetooth\0"
    "Souris Bluetooth lue par la puce\0"
    "Souris Bluetooth : bouge-la ou clique\0"
    "molette : choisir     clic : valider\0"
    "gauche / droite\0"
    "pause, reprendre, rejouer\0"
    "En pause ou perdu, clic molette : menu\0"
    "En pause, clic droit : rendre la souris\0"
    "Ctrl+C : quitter tout de suite\0"
    "Clic : retour\0"
    "Quatre !\0"
    "Combo\0"
    "Pause\0"
    "Perdu !\0"
    "Souris rendue : clique ici pour jouer\0";

/* ---- écriture des ordres ---- */

static u8 *o; /* où écrire */
#define PLACE_MAX 72 /* aucun objet n'écrit plus */

static void rect(int x, int y, int l, int h, int r, int c, int m1, int m2, int a)
{
    u8 *p = o;
    p[0] = O_RECT;
    p[1] = x;
    p[2] = y;
    p[3] = l;
    p[4] = h;
    p[5] = r;
    p[6] = c;
    p[7] = m1;
    p[8] = m2;
    p[9] = a;
    o = p + 10;
}

static void efface(int x, int y, int l, int h) { rect(x, y, l, h, 0, PANNEAU, 0, 0, 255); }

static void contour(int x, int y, int l, int h, int c, int m, int e)
{
    rect(x, y, l, h, 12, c, m, 255, e);
    o[-10] = O_CADRE; /* mêmes champs, sauf les trois derniers : m a e */
}

static void tampon(int motif, int x, int y, int c)
{
    u8 *p = o;
    p[0] = O_TAMPON;
    p[1] = motif;
    p[2] = x;
    p[3] = y;
    p[4] = c;
    o = p + 5;
}

/* Ouvre un texte ; on ajoute ensuite des lettres, et fermer_texte compte. */
static u8 *ouvrir_texte(int x, int y, int t, int c)
{
    u8 *p = o;
    p[0] = O_TEXTE;
    p[1] = x;
    p[2] = y;
    p[3] = t;
    p[4] = c;
    o = p + 6;
    return p;
}
static void fermer_texte(u8 *p) { p[5] = o - p - 6; }

static void lettres(u32 n)
{
    const char *s = textes;
    while (n)
        if (!*s++) n--;
    while (*s) *o++ = *s++;
}

static void texte(int x, int y, int t, int c, u32 n)
{
    u8 *p = ouvrir_texte(x, y, t, c);
    lettres(n);
    fermer_texte(p);
}

static void chiffres(u32 v)
{
    u8 s[10];
    int i = 0;
    do {
        s[i++] = '0' + v % 10;
        v /= 10;
    } while (v);
    while (i) *o++ = s[--i];
}

static void ecrire_nombre(int x, int y, u32 v)
{
    u8 *p = ouvrir_texte(x, y, 7 | GRAS, TEXTE);
    chiffres(v);
    fermer_texte(p);
}

/* Bonus au milieu de la grille, suivi de "x2" ou plus. */
static void bonus(int y, int c, u32 n, u32 v)
{
    u8 *p = ouvrir_texte(GX + 40, y, 12 | CENTRE | GRAS, c);
    lettres(n);
    if (v > 1) {
        *o++ = ' ';
        *o++ = 'x';
        chiffres(v > 99 ? 99 : v);
    }
    fermer_texte(p);
}

static void piece(int motif, int x, int y, u32 p, u32 rot)
{
    u32 f = tb_forme(p, rot);
    int i;
    for (i = 0; i < 16; i++, f <<= 1)
        if (f & 0x8000) tampon(motif, x + ((i & 3) << 3), y + ((i >> 2) << 3), p);
}

/* ---- ce qui est déjà dessiné ---- */

#define NB_OBJETS 40
static u16 vus[NB_OBJETS]; /* empreinte de chaque objet dessiné, 0 : pas encore */
static u8 propre;          /* objets et grille à jour : seul le calque bouge */
static u8 cases[TB_L * TB_H / 2]; /* grille affichée */
static u8 posees, px, py, eclair;  /* position affichée de la pièce, images d'éclair restantes */
static u32 eclat_lignes;
static u8 message, msg_combo, msg_chaine; /* bonus affiché, images restantes */
static u8 son, son_ton;
static u8 musique, croche, mesure, lu; /* mesure à envoyer, sa place dans l'air et dans les notes */
#define ECLAIR 20
#define MESSAGE 55

void ecran_neuf(void)
{
    u32 i;
    for (i = 0; i < NB_OBJETS; i++) vus[i] = 0;
    for (i = 0; i < sizeof cases; i++) cases[i] = 0; /* l'objet "grille" la dessine vide */
}
void ecran_change(void) { propre = 0; }
void ecran_partie(void) /* aussi au démarrage : la mémoire de la puce n'est pas à zéro */
{
    posees = 255;
    eclair = message = 0;
    mesure = 24; /* l'air reprend au début */
}
void ecran_lignes(const tb_etat *e)
{
    eclat_lignes = e->pleines;
    eclair = ECLAIR;
    msg_combo = e->combo;
    msg_chaine = e->chaine;
    message = msg_combo > 1 || msg_chaine ? MESSAGE : 0;
}

/* timbre (0 doux, 1 carré, 2 sourd), durée d'une note, force, nombre, notes */
#define SON_MAX 12
static const u8 sons[SON_PERDU][SON_MAX] = {
    {0, 3, 50, 1, 72},
    {2, 6, 130, 1, 43},
    {1, 6, 90, 3, 67, 71, 74},
    {1, 8, 90, 4, 67, 72, 76, 79},
    {1, 7, 110, 7, 60, 64, 67, 72, 76, 79, 84},
    {1, 16, 100, 5, 67, 63, 60, 55, 48},
};
void ecran_son(u32 n, u32 ton)
{
    if (n && n < son) return; /* SON_AUCUN : oublie celui qui attend */
    son = n;
    son_ton = ton;
}

/* Korobeïniki, air populaire russe : 8 mesures jouées deux fois, puis 8 autres. Chaque
 * mesure dure 8 croches. Base : sol 4. */
static const u8 air[] = {
    0x29, 0x14, 0x15, 0x27, 0x15, 0x14, 0x22, 0x12, 0x15, 0x29, 0x17, 0x15, 0x34, 0x15, 0x27, 0x29, 0x25, 0x22, 0x42,
    0x37, 0x1A, 0x2E, 0x1C, 0x1A, 0x39, 0x15, 0x29, 0x17, 0x15, 0x24, 0x14, 0x15, 0x27, 0x29, 0x25, 0x22, 0x42,
    0x49, 0x45, 0x47, 0x44, 0x45, 0x42, 0x41, 0x44, 0x49, 0x45, 0x47, 0x44, 0x25, 0x29, 0x4E, 0x8D,
};
static const u8 basses[16] = {39, 44, 39, 44, 37, 35, 39, 44, 44, 39, 44, 39, 44, 39, 44, 39};
void ecran_musique(u32 c)
{
    musique = 1;
    croche = c;
}
static void portee(int timbre, int force, int base)
{
    u8 *p = o;
    p[0] = O_MUSIQUE;
    p[1] = timbre;
    p[2] = croche;
    p[3] = force;
    p[4] = base;
    p[5] = 0;
    o = p + 6;
}
static void jouer_mesure(void)
{
    u8 *p = o;
    u32 reste = 8, i;
    musique = 0;
    portee(3, 46, 67);
    if (!croche) return;
    if (mesure == 24) mesure = 0;
    if (mesure == 0 || mesure == 8) lu = 0;
    while (reste) {
        *o = air[lu++];
        reste -= *o++ >> 4;
    }
    p[5] = o - p - 6;
    p = o;
    portee(4, 60, basses[mesure < 8 ? mesure : mesure - 8]);
    p[5] = 8;
    for (i = 0; i < 8; i++) *o++ = (i & 1) ? 0x1D : 0x11;
    mesure++;
}

static void bruiter(void)
{
    const u8 *s = sons[son - 1];
    u32 i, n = s[3] + 4;
    *o++ = O_SON;
    for (i = 0; i < n; i++) *o++ = i < 4 ? s[i] : s[i] + son_ton;
    son = 0;
}

/* Panneaux : x y l h. Le premier sert au menu et à l'aide, les autres au jeu */
static const u8 panneaux[5][4] = {{16, 5, 208, 166}, {11, 5, 86, 166}, {106, 5, 123, 48}, {106, 59, 123, 34}, {106, 99, 123, 72}};
static const u8 noms_y[5] = {9, 19, 29, 39, 64};

/* Les objets d'un écran, dessinés en brouillon à la suite ; ecran_image ne garde que
 * ceux dont les octets ont changé. Un objet qui n'écrit rien termine la liste. */
static void copier(u32 de, u32 a)
{
    while (de < a) *o++ = style[de++];
}

static void cadres(const tb_vue *v, u32 i, u32 nb, const u8 *p)
{
    u32 niveau = v->e.niveau;
    p += i << 2;
    if (i < nb) {
        rect(p[0], p[1], p[2], p[3], 12, PANNEAU, 0, 0, 255);
        return;
    }
    p -= nb << 2;
    while (niveau >= 7) niveau -= 7;
    contour(p[0], p[1], p[2], p[3], niveau, -80, 6);
    contour(p[0], p[1], p[2], p[3], niveau, 0, 2);
}

/* Pseudo de la clé : trois syllabes tirées de son adresse Bluetooth, toujours les mêmes. */
static void pseudo(void)
{
    static const char sons_[] = "bdfgjklmnprstvzcaeio";
    u32 h = pf_adresse() * 0x9E3779B1u, i;
    for (i = 0; i < 3; i++, h <<= 6) {
        *o++ = sons_[h >> 28] - (i ? 0 : 32);
        *o++ = sons_[16 + (h >> 26 & 3)];
    }
}

/* « Pseudo record N » : 24 lettres au plus, une annonce Bluetooth en accepte 26. */
static void annoncer(const tb_vue *v)
{
    u8 *p = o;
    *p = O_ANNONCE;
    o = p + 2;
    if (v->annonce) {
        pseudo();
        lettres(T_NOM);
        chiffres(v->record);
    }
    p[1] = o - p - 2;
}

static void objet_menu(const tb_vue *v, u32 i)
{
    /* titre en petits blocs : DONGLE et TRIS pour chaque ligne, colonne 0 = bit 0 */
    static const u32 titre[10] = {0xe2e973, 0x1d77, 0x222b55, 0x552, 0x62ad55, 0x1d32, 0x22a955, 0x1152, 0xeee973, 0x1d52};
    static const u8 couleurs[10] = {6, 2, 3, 4, 0, 1, 5, 6, 2, 3};
    if (i < 10) {
        int x = i & 1 ? 150 : 25;
        const u8 *c = (i & 1 ? couleurs + 6 : couleurs) - 1;
        u32 l = titre[i], debuts = i & 1 ? 0x511 : 0x222111; /* première colonne de chaque lettre */
        for (; l; l >>= 1, debuts >>= 1, x += 5) {
            c += debuts & 1;
            if (l & 1) tampon(PETIT, x, 25 + (i >> 1) * 5, *c);
        }
        return;
    }
    i -= 10;
    if (i < 6) {
        int y = 84 + i * 11, t = 7 | CENTRE, c = TEXTE;
        efface(70, y, 100, 11);
        if (i == v->choix) {
            rect(72, y + 1, 96, 9, 14, TEXTE, 0, -25, 255); /* en retrait : efface() n'en laisse rien */
            t |= GRAS;
            c = ENCRE;
        }
        texte(120, y + 1, t, c, (i == 2 && v->muet ? T_QUITTER - 2 + v->muet : i == 3 && v->annonce ? T_OUI - 3 : T_JOUER) + i);
    } else if (i == 6) {
        u8 *p;
        efface(40, 62, 160, 11);
        p = ouvrir_texte(120, 63, 7 | CENTRE, GRIS);
        lettres(v->annonce ? T_DIFFUSE : T_PUCE);
        if (v->annonce) pseudo();
        fermer_texte(p);
    } else if (i == 7) {
        efface(60, 73, 120, 10);
        texte(112, 74, 7 | CENTRE, GRIS, T_RECORD);
        ecrire_nombre(132, 74, v->record);
        annoncer(v);
    } else if (i == 8) {
        efface(30, 150, 180, 10);
        texte(120, 151, 6 | CENTRE, v->souris ? 4 : 3, v->souris ? T_LUE : T_PAS_LUE);
    } else if (i == 9) {
        texte(120, 160, 6 | CENTRE, GRIS, T_AIDE_MENU);
    }
}

static void objet_aide(u32 i)
{
    static const u8 l[13] = {T_COMMANDES, T_CLIC_GD, T_CLIC_M, T_BAS, T_HAUT, T_GD, T_TOURNER, T_CHUTE, T_PRR,
        T_AIDE1, T_AIDE2, T_AIDE3, T_RETOUR};
    static const u8 pos[13] = {14, 34, 46, 58, 70, 34, 46, 58, 70, 92, 104, 116, 146};
    if (i < 13) texte(i >= 5 && i < 9 ? 112 : 28, pos[i], i ? 7 : 11 | GRAS, i && i < 5 ? GRIS : TEXTE, l[i]);
}

static void objet_jeu(const tb_vue *v, u32 i)
{
    static const u8 aide[3][8] = {
        {T_CLIC_GD, T_CLIC_M, T_BAS, T_HAUT, T_BOUGER, T_TOURNER, T_CHUTE, T_PAUSE},
        {T_HAUT, T_CLIC_M, T_CLIC_D, T_RIEN, T_REPRENDRE, T_MENU, T_RENDRE, T_RIEN},
        {T_HAUT, T_CLIC_M, T_RIEN, T_RIEN, T_REJOUER, T_MENU, T_RIEN, T_RIEN}};
    const tb_etat *e = &v->e;
    u32 j, val;
    if (i < 10) { /* grille vide, deux lignes à la fois */
        for (j = 0; j < 4; j++) {
            tampon((j & 1) ? VIDE_B : VIDE_A, GX + ((j & 1) << 3), GY + (((i << 1) + (j >> 1)) << 3), 0);
            o[-5] = O_SERIE;
            *o++ = 5;
            *o++ = 16;
        }
        return;
    }
    i -= 10;
    if (i < 5) {
        texte(112, noms_y[i], 7, GRIS, T_RECORD + i);
        return;
    }
    i -= 5;
    if (i < 4) {
        efface(140, noms_y[i], i == 3 ? 16 : 60, 10);
        ecrire_nombre(142, noms_y[i], i == 0 ? v->record : i == 1 ? e->score : i == 2 ? e->lignes : e->niveau);
    } else if (i == 4) {
        efface(150, 63, 40, 26);
        j = e->suivante ? 4 : 0;
        piece(BLOC, 152 + j, 72 - j, e->suivante, 0);
    } else if (i == 5) { /* avancée vers le niveau suivant */
        val = e->lignes - e->niveau * 10u;
        if (val > 10) val = 10;
        rect(160, 42, 62, 4, 8, PANNEAU, 30, 30, 255);
        if (val) rect(160, 42, 2 + val * 6, 4, 8, 4, 40, -20, 255);
    } else if (i < 10) {
        const u8 *a = aide[e->fini ? 2 : v->pause] + i - 6;
        int y = 24 + i * 14;
        efface(110, y, 117, 12);
        texte(112, y, 6, GRIS, a[0]);
        texte(164, y, 6, TEXTE, a[4]);
        if (e->fini && i == 6) annoncer(v); /* le record vient peut-être de tomber */
    }
}

static void objet(const tb_vue *v, u32 i)
{
    static const u8 debut[6] = {0, 44, 90, 123, 146, sizeof style}; /* palette, motifs */
    u32 nb = v->ecran == JEU ? 4 : 1;
    if (i < 5) {
        copier(debut[i], debut[i + 1]);
        return;
    }
    i -= 5;
    if (!i) {
        *o++ = O_FOND;
        *o++ = FOND1;
        *o++ = FOND2;
        return;
    }
    i--;
    if (i < nb + nb) {
        cadres(v, i, nb, panneaux[nb == 4]);
        return;
    }
    i -= nb + nb;
    if (nb == 4) objet_jeu(v, i);
    else if (v->ecran == MENU) objet_menu(v, i);
    else objet_aide(i);
}

/* ---- calque : tout ce qui bouge ---- */

static u32 vers(u32 de, u32 a) /* la moitié du chemin à chaque image, au moins 1 */
{
    if (de < a) return de + ((a - de + 1) >> 1);
    return de - ((de - a + 1) >> 1);
}

static int dessiner_calque(const tb_vue *v)
{
    const tb_etat *e = &v->e;
    int y, i, encore = 0;
    *o++ = O_CALQUE;
    if (v->ecran == JEU) {
        if (!e->fini) {
            /* décalé de 16 : x et y peuvent être négatifs contre un bord */
            u32 tx = GX + 16 + e->x * 8, ty = GY + 16 + e->y * 8;
            if (posees != e->posees) { /* nouvelle pièce */
                posees = e->posees;
                px = tx;
                py = ty;
            }
            px = vers(px, tx);
            py = vers(py, ty);
            encore = px != tx || py != ty;
            piece(FANTOME, tx - 16, GY + (tb_fond(e) << 3), e->piece, e->rot);
            piece(BLOC, px - 16, py - 16, e->piece, e->rot);
        }
        if (v->pause || e->fini || !v->prise) eclair = message = 0; /* tout doit tenir dans un paquet */
        if (eclair) {
            u32 t = ECLAIR - eclair, h = e->score;
            int n = 0;
            for (y = 0; y < TB_H; y++) {
                if (!(eclat_lignes & (1u << y))) continue;
                rect(GX, GY + (y << 3), 80, 8, 4, BLANC, 0, 0, eclair * 12);
                for (i = 0; i < 5; i++, n++) { /* éclats : trajectoires calculées, rien à retenir */
                    int ex, ey;
                    h = h * 109 + 57 + n;
                    ex = GX + (int)((h >> 4) & 63) + 8 + (((int)(h & 15) - 7) * (int)t >> 2);
                    ey = GY + (y << 3) - (int)(((h >> 10) & 7) + 4) * (int)t / 4 + (int)(t * t >> 3);
                    if (ex > 0 && ex < 236 && ey > 0 && ey < 172) tampon(ECLAT, ex, ey, (h >> 13) & 3 ? BLANC : 3);
                }
            }
            eclair--;
            encore = 1;
        }
        if (message) { /* monte vite puis s'arrête */
            y = message > 35 ? message + 5 : 40;
            if (msg_chaine) bonus(y, 3, T_QUATRE, msg_chaine);
            if (msg_combo > 1) bonus(y + 15, 0, T_COMBO, msg_combo);
            message--;
            encore = 1;
        }
        if (v->pause || e->fini) {
            rect(GX, GY, 80, 160, 4, FOND2, 0, 0, 170);
            if (v->prise) texte(GX + 40, 78, 16 | CENTRE | GRAS, e->fini ? 6 : TEXTE, e->fini ? T_PERDU : T_PAUSE2);
        }
    }
    if (!v->prise) {
        rect(30, 80, 180, 18, 16, TEXTE, 0, -25, 245);
        texte(120, 85, 7 | CENTRE | GRAS, ENCRE, T_RENDUE);
    }
    *o++ = O_FIN;
    return encore;
}

u32 ecran_image(const tb_vue *v, u8 *p, u32 n, u32 max, int *encore)
{
    u32 i, k;
    u8 *fin = p + max;
    o = p + n;
    *encore = 1;
    if (son) bruiter();
    if (musique) jouer_mesure();
    if (propre) goto calque;
    for (i = 0; i < NB_OBJETS; i++) {
        u8 *q = o;
        if (o + PLACE_MAX > fin) return o - p;
        objet(v, i);
        if (o == q) break;
        k = 1;
        for (const u8 *c = q; c < o; c++) k = (k * 37 + *c) & 0xFFFF;
        if (!k) k = 1;
        if (k == vus[i]) o = q;
        vus[i] = k;
    }
    if (v->ecran == JEU)
        for (i = 0; i < TB_L * TB_H; i++) {
            u32 a = cases[i >> 1], b = v->e.grille[i >> 1], x, y;
            if (a == b) {
                i |= 1;
                continue;
            }
            if (i & 1) a >>= 4, b >>= 4;
            a &= 15;
            b &= 15;
            if (a == b) continue;
            if (o + 10 > fin) return o - p;
            y = 0;
            for (x = i; x >= TB_L; x -= TB_L) y++;
            if (a) tampon((x & 1) ? VIDE_B : VIDE_A, GX + (x << 3), GY + (y << 3), 0);
            if (b) tampon(BLOC, GX + (x << 3), GY + (y << 3), b - 1);
            cases[i >> 1] = (i & 1) ? (cases[i >> 1] & 15) | b << 4 : (cases[i >> 1] & 0xF0) | b;
        }
    propre = 1;
calque:
    /* le calque part d'un seul bloc, dans un paquet qui a la place */
    if (max - (o - p) < (eclair ? 226u : 120u) && o - p > (int)n) return o - p;
    *encore = dessiner_calque(v);
    return o - p;
}
