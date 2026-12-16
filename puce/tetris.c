#include "tetris.h"

/* Grilles 4x4, bit 15 = haut gauche, rotations horaires. Ordre : I J L O S T Z */
static const u16 formes[7][4] = {
    {0x0F00, 0x2222, 0x00F0, 0x4444}, {0x8E00, 0x6440, 0x0E20, 0x44C0},
    {0x2E00, 0x4460, 0x0E80, 0xC440}, {0x6600, 0x6600, 0x6600, 0x6600},
    {0x6C00, 0x4620, 0x06C0, 0x8C40}, {0x4E00, 0x4640, 0x0E40, 0x4C40},
    {0xC600, 0x2640, 0x0C60, 0x4C80},
};
static const u16 points[5] = {0, 40, 100, 300, 1200};
static const s8 decalages[5] = {0, -1, 1, -2, 2};

static u32 lire(const u8 *g, int x, int y)
{
    int i = y * TB_L + x;
    return (i & 1) ? g[i >> 1] >> 4 : g[i >> 1] & 15;
}

static void ecrire(u8 *g, int x, int y, u32 v)
{
    int i = y * TB_L + x;
    u8 *p = &g[i >> 1];
    *p = (i & 1) ? (*p & 0x0F) | (v << 4) : (*p & 0xF0) | v;
}

static int libre(const tb_etat *e, int rot, int x, int y)
{
    u32 f = formes[e->piece][rot];
    int i;
    for (i = 0; i < 16; i++) {
        int cx = x + (i & 3), cy = y + (i >> 2);
        if (!((f << i) & 0x8000)) continue;
        if (cx < 0 || cx >= TB_L || cy < 0 || cy >= TB_H) return 0;
        if (lire(e->grille, cx, cy)) return 0;
    }
    return 1;
}

static void poser(const tb_etat *e, u8 *g, int y, u32 v)
{
    u32 f = formes[e->piece][e->rot];
    int i;
    for (i = 0; i < 16; i++)
        if ((f << i) & 0x8000)
            ecrire(g, e->x + (i & 3), y + (i >> 2), v);
}

/* Sac de 7 : chaque pièce sort une fois avant de revenir. */
static u32 tirer(tb_etat *e)
{
    u32 a = e->alea, p;
    a ^= (a << 7) & 0xFFFF;
    a ^= a >> 9;
    a ^= (a << 8) & 0xFFFF;
    e->alea = a;
    if (e->sac == 0x7F) e->sac = 0;
    p = a & 7;
    while (p == 7 || ((e->sac << (7 - p)) & 0x80)) p = (p + 1) & 7;
    e->sac |= 1u << p;
    return p;
}

static void apparaitre(tb_etat *e)
{
    e->piece = e->suivante;
    e->suivante = tirer(e);
    e->rot = 0;
    e->x = 3;
    e->y = 0;
    if (!libre(e, 0, 3, 0)) e->fini = 1;
}

static void verrouiller(tb_etat *e)
{
    int x, y, dest = TB_H - 1, n;
    u32 gain;
    poser(e, e->grille, e->y, e->piece + 1);
    e->posees++;
    for (y = TB_H - 1; y >= 0; y--) {
        int pleine = 1;
        for (x = 0; x < TB_L; x++)
            if (!lire(e->grille, x, y)) pleine = 0;
        if (pleine) {
            e->pleines |= 1u << y;
            continue;
        }
        for (x = 0; x < TB_L / 2; x++)
            e->grille[dest * (TB_L / 2) + x] = e->grille[y * (TB_L / 2) + x];
        dest--;
    }
    n = dest + 1;
    for (x = 0; x < n * (TB_L / 2); x++) e->grille[x] = 0;

    if (!n) e->combo = 0;
    else {
        gain = points[n] + e->combo * 50u;
        if (n < 4) e->chaine = 0;
        else if (e->chaine++) gain += 600; /* quadruple sur quadruple : moitié en plus */
        e->combo++;
        e->score += gain * (e->niveau + 1u);
    }
    for (; n; n--) {
        e->lignes++;
        /* Niveau suivant toutes les 10 lignes, sans division. */
        if (e->lignes == (e->niveau + 1) * 10 && e->niveau < 20) e->niveau++;
    }
    apparaitre(e);
}

static int descendre(tb_etat *e)
{
    if (libre(e, e->rot, e->x, e->y + 1)) {
        e->y++;
        return 1;
    }
    verrouiller(e);
    return 0;
}

static void nouveau(tb_etat *e, u32 graine)
{
    u8 *p = (u8 *)e;
    u32 i;
    for (i = 0; i < sizeof *e; i++) p[i] = 0;
    e->alea = graine ? graine : 0xACE1;
    e->suivante = tirer(e);
    apparaitre(e);
}

u32 tb_forme(u32 piece, u32 rot) { return formes[piece][rot]; }

int tb_fond(const tb_etat *e)
{
    int y = e->y;
    while (libre(e, e->rot, e->x, y + 1)) y++;
    return y;
}

#ifdef TB_TESTS
static void repondre(const tb_etat *e, u8 *r)
{
    u32 i;
    r[0] = 'T';
    r[1] = 'B';
    r[2] = e->fini;
    r[3] = e->suivante;
    r[4] = e->niveau;
    r[5] = 0;
    r[6] = e->lignes;
    r[7] = e->lignes >> 8;
    r[8] = e->score;
    r[9] = e->score >> 8;
    r[10] = e->score >> 16;
    r[11] = e->score >> 24;
    for (i = 0; i < sizeof e->grille; i++) r[12 + i] = e->grille[i];
    if (!e->fini) {
        poser(e, r + 12, tb_fond(e), TB_FANTOME);
        poser(e, r + 12, e->y, e->piece + 1); /* par-dessus le fantôme */
    }
}

#endif

int tb_commande(tb_etat *e, const u8 *c, u32 taille, u8 *rep)
{
    int i, r;
    e->pleines = 0;
    if (!taille || c[0] > TB_LIRE) return 0;
    if (c[0] == TB_NOUVEAU) {
        if (taille < 3) return 0;
        nouveau(e, c[1] | (c[2] << 8));
    } else if (!e->fini) {
        if (c[0] == TB_GAUCHE) {
            if (libre(e, e->rot, e->x - 1, e->y)) e->x--;
        } else if (c[0] == TB_DROITE) {
            if (libre(e, e->rot, e->x + 1, e->y)) e->x++;
        } else if (c[0] == TB_TOURNE) {
            r = (e->rot + 1) & 3;
            for (i = 0; i < 5; i++)
                if (libre(e, r, e->x + decalages[i], e->y)) {
                    e->rot = r;
                    e->x += decalages[i];
                    break;
                }
        } else if (c[0] == TB_BAS) {
            if (descendre(e)) e->score++;
        } else if (c[0] == TB_CHUTE) {
            while (descendre(e)) e->score += 2;
        } else if (c[0] == TB_TIC) {
            descendre(e);
        }
    }
#ifdef TB_TESTS
    if (rep) repondre(e, rep);
#else
    (void)rep;
#endif
    return 1;
}
