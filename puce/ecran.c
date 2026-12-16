#include "ecran.h"

enum { VIDE_A, VIDE_B, BLOC, FANTOME, ECLAT };                               /* motifs */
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
};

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

static void texte(int x, int y, int t, int c, const char *s)
{
    u8 *p = o;
    u32 n = 0;
    p[0] = O_TEXTE;
    p[1] = x;
    p[2] = y;
    p[3] = t;
    p[4] = c;
    for (; s[n]; n++) p[6 + n] = s[n];
    p[5] = n;
    o = p + 6 + n;
}

static void nombre(int x, int y, int t, u32 v)
{
    char s[11];
    int i = 10;
    s[10] = 0;
    do {
        s[--i] = '0' + v % 10;
        v /= 10;
    } while (v);
    texte(x, y, t, TEXTE, s + i);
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
static u32 vus[NB_OBJETS];
static u8 cases[TB_L * TB_H / 2]; /* grille affichée */
static u8 posees, px, py, eclair;  /* position affichée de la pièce, images d'éclair restantes */
static u32 eclat_lignes;
static u8 complet;                /* les objets fixes sont tous dessinés */
#define JAMAIS 0xFFFFFFFFu
#define ECLAIR 20

void ecran_neuf(void)
{
    u32 i;
    for (i = 0; i < NB_OBJETS; i++) vus[i] = JAMAIS;
    for (i = 0; i < sizeof cases; i++) cases[i] = 0; /* l'objet "grille" la dessine vide */
    complet = 0;
}
void ecran_partie(void) { posees = 255; eclair = 0; }
void ecran_lignes(u32 pleines) { eclat_lignes = pleines; eclair = ECLAIR; }

/* Panneaux : x y l h. Le premier sert au menu et à l'aide, les autres au jeu */
static const u8 panneaux[5][4] = {{16, 5, 208, 166}, {11, 5, 86, 166}, {106, 5, 123, 48}, {106, 59, 123, 34}, {106, 99, 123, 72}};
static const char *const noms[5] = {"Record", "Score", "Lignes", "Niveau", "Suivante"};
static const u8 noms_y[5] = {9, 19, 29, 39, 64};

/* Les objets d'un écran. Renvoie la clé de l'objet i : on le redessine si elle change.
 * dessine = 0 : seulement la clé. JAMAIS : pas d'objet. */
static u32 commun(const tb_vue *v, u32 i, int dessine, u32 premier, u32 nb)
{
    const u8 *p;
    u32 niveau = v->e->niveau, j;
    if (i == 0) {
        if (dessine) {
            for (j = 0; j < 44; j++) *o++ = style[j]; /* la palette */
        }
        return 0;
    }
    if (i == 1) {
        if (dessine) {
            *o++ = O_FOND;
            *o++ = FOND1;
            *o++ = FOND2;
        }
        return 0;
    }
    i -= 2;
    if (i < nb) {
        p = panneaux[premier + i];
        if (dessine) rect(p[0], p[1], p[2], p[3], 12, PANNEAU, 0, 0, 255);
        return 0;
    }
    i -= nb;
    if (i >= nb) return JAMAIS;
    while (niveau >= 7) niveau -= 7;
    p = panneaux[premier + i];
    if (dessine) {
        contour(p[0], p[1], p[2], p[3], niveau, -80, 6);
        contour(p[0], p[1], p[2], p[3], niveau, 0, 2);
    }
    return niveau;
}

static u32 objet_menu(const tb_vue *v, u32 i, int dessine)
{
    static const char titre[5][22] = {"777 333 444 555 1 666", " 7  3    4  5 5 1 6  ", " 7  33   4  55  1 666",
                                      " 7  3    4  5 5 1   6", " 7  333  4  5 5 1 666"};
    static const char *const choix[4] = {"Jouer", "Commandes", "Rendre la souris", "Quitter"};
    u32 j;
    if (i < 10) { /* chaque ligne du titre en deux moitiés */
        if (dessine)
            for (j = (i & 1) ? 11 : 0; j < ((i & 1) ? 21u : 11u); j++)
                if (titre[i >> 1][j] != ' ') tampon(BLOC, 36 + (j << 3), 17 + ((i >> 1) << 3), titre[i >> 1][j] - '1');
        return 0;
    }
    i -= 10;
    if (i < 4) {
        u32 actif = i == v->choix;
        int y = 90 + i * 11;
        if (dessine) {
            efface(70, y, 100, 11);
            if (actif) rect(72, y, 96, 10, 14, TEXTE, 0, -25, 255);
            texte(120, y + 1, 7 | CENTRE | (actif ? GRAS : 0), actif ? ENCRE : TEXTE, choix[i]);
        }
        return actif;
    }
    if (i == 4) {
        if (dessine) texte(120, 63, 7 | CENTRE, GRIS, "Tout est dessin\xe9" " par la puce Bluetooth");
        return 0;
    }
    if (i == 5) {
        if (dessine) {
            efface(60, 73, 120, 10);
            texte(112, 74, 7 | CENTRE, GRIS, "Record");
            nombre(132, 74, 7 | GRAS, v->record);
        }
        return v->record;
    }
    if (i == 6) {
        if (dessine) {
            efface(30, 141, 180, 10);
            texte(120, 142, 6 | CENTRE, v->souris ? 4 : 3, v->souris ? "Souris Bluetooth lue par la puce" : "Souris Bluetooth : bouge-la ou clique");
        }
        return v->souris;
    }
    if (i == 7) {
        if (dessine) texte(120, 155, 6 | CENTRE, GRIS, "molette : choisir     clic : valider");
        return 0;
    }
    return JAMAIS;
}

static u32 objet_aide(u32 i, int dessine)
{
    static const char *const l[13] = {"Commandes", "Clic gauche / droit", "Clic molette", "Molette bas", "Molette haut",
        "gauche / droite", "tourner", "chute", "pause, reprendre, rejouer",
        "En pause ou perdu, clic molette : menu", "En pause, clic droit : rendre la souris",
        "Ctrl+C : quitter tout de suite", "Clic : retour"};
    static const u8 pos[13] = {14, 34, 46, 58, 70, 34, 46, 58, 70, 92, 104, 116, 146};
    if (i >= 13) return JAMAIS;
    if (dessine) texte(i >= 5 && i < 9 ? 112 : 28, pos[i], i ? 7 : 11 | GRAS, i && i < 5 ? GRIS : TEXTE, l[i]);
    return 0;
}

static u32 objet_jeu(const tb_vue *v, u32 i, int dessine)
{
    static const char *const aide[3][8] = {
        {"clic gauche / droit", "clic molette", "molette bas", "molette haut", "bouger", "tourner", "chute", "pause"},
        {"molette haut", "clic molette", "clic droit", "", "reprendre", "menu", "rendre la souris", ""},
        {"molette haut", "clic molette", "", "", "rejouer", "menu", "", ""}};
    const tb_etat *e = v->e;
    u32 j, k, val;
    if (i < 10) { /* grille vide, deux lignes à la fois */
        if (dessine)
            for (j = 0; j < 4; j++) {
                tampon((j & 1) ? VIDE_B : VIDE_A, GX + ((j & 1) << 3), GY + (((i << 1) + (j >> 1)) << 3), 0);
                o[-5] = O_SERIE;
                *o++ = 5;
                *o++ = 16;
            }
        return 0;
    }
    i -= 10;
    if (i < 5) {
        if (dessine) texte(112, noms_y[i], 7, GRIS, noms[i]);
        return 0;
    }
    i -= 5;
    if (i < 4) {
        val = i == 0 ? v->record : i == 1 ? e->score : i == 2 ? e->lignes : e->niveau;
        if (dessine) {
            efface(140, noms_y[i], i == 3 ? 16 : 60, 10);
            nombre(142, noms_y[i], 7 | GRAS, val);
        }
        return val;
    }
    if (i == 4) {
        if (dessine) {
            efface(150, 63, 40, 26);
            piece(BLOC, e->suivante == 0 ? 152 : 156, e->suivante == 0 ? 72 : 68, e->suivante, 0);
        }
        return e->suivante;
    }
    if (i == 5) { /* avancée vers le niveau suivant */
        val = e->lignes - e->niveau * 10u;
        if (val > 10) val = 10;
        if (dessine) {
            rect(160, 42, 62, 4, 8, PANNEAU, 30, 30, 255);
            if (val) rect(160, 42, 2 + val * 6, 4, 8, 4, 40, -20, 255);
        }
        return val;
    }
    i -= 6;
    if (i < 4) {
        k = e->fini ? 2 : v->pause ? 1 : 0;
        if (dessine) {
            int y = 108 + i * 14;
            efface(110, y, 117, 12);
            texte(112, y, 6, GRIS, aide[k][i]);
            texte(164, y, 6, TEXTE, aide[k][4 + i]);
        }
        return k;
    }
    return JAMAIS;
}

static u32 objet(const tb_vue *v, u32 i, int dessine)
{
    u32 nb = v->ecran == JEU ? 4 : 1, premier = v->ecran == JEU ? 1 : 0;
    if (i < 4) { /* les motifs, rangés après la palette */
        static const u8 debut[5] = {44, 90, 123, 146, sizeof style};
        u32 j;
        if (!dessine) return 0;
        for (j = debut[i]; j < debut[i + 1]; j++) *o++ = style[j];
        return 0;
    }
    i -= 4;
    if (i < 2 + nb + nb) return commun(v, i, dessine, premier, nb);
    i -= 2 + nb + nb;
    return v->ecran == JEU ? objet_jeu(v, i, dessine) : v->ecran == MENU ? objet_menu(v, i, dessine) : objet_aide(i, dessine);
}

/* ---- calque : tout ce qui bouge ---- */

static u32 vers(u32 de, u32 a) /* la moitié du chemin à chaque image, au moins 1 */
{
    if (de < a) return de + ((a - de + 1) >> 1);
    return de - ((de - a + 1) >> 1);
}

static int calque(const tb_vue *v)
{
    const tb_etat *e = v->e;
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
        if (v->pause || e->fini || !v->prise) eclair = 0; /* tout doit tenir dans un paquet */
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
        if (v->pause || e->fini) {
            rect(GX, GY, 80, 160, 4, FOND2, 0, 0, 170);
            if (v->prise) texte(GX + 40, 78, 16 | CENTRE | GRAS, e->fini ? 6 : TEXTE, e->fini ? "Perdu !" : "Pause");
        }
    }
    if (!v->prise) {
        rect(30, 80, 180, 18, 16, TEXTE, 0, -25, 245);
        texte(120, 85, 7 | CENTRE | GRAS, ENCRE, "Souris rendue : clique ici pour jouer");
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
    for (i = 0; i < NB_OBJETS; i++) {
        k = objet(v, i, 0);
        if (k == JAMAIS && i >= 4) break;
        if (k == vus[i]) continue;
        if (o + PLACE_MAX > fin) return o - p;
        objet(v, i, 1);
        vus[i] = k;
    }
    if (v->ecran == JEU)
        for (i = 0; i < TB_L * TB_H; i++) {
            u32 a = cases[i >> 1], b = v->e->grille[i >> 1], x, y;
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
    /* le calque part d'un seul bloc, dans un paquet qui a la place */
    if (max - (o - p) < 200 && o - p > 12) return o - p;
    *encore = calque(v);
    return o - p;
}
