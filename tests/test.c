#undef NDEBUG
#define TB_TESTS
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../puce/tetris.c"

static u8 r[TB_REPONSE + 8];
static void op(tb_etat *e, u8 o) { assert(tb_commande(e, &o, 1, r)); }
static int visibles(const u8 *g) { int n = 0; for (int i = 0; i < 200; i++) { u32 v = lire(g, i % 10, i / 10); n += v && v != TB_FANTOME; } return n; }
static int pleines(const u8 *g) { int n = 0; for (int i = 0; i < 200; i++) n += !!lire(g, i % 10, i / 10); return n; }

int main(void)
{
    tb_etat e;
    u8 n[3] = {TB_NOUVEAU, 1, 2};
    for (int p = 0; p < 7; p++) for (int k = 0; k < 4; k++) {
        assert(__builtin_popcount(formes[p][k]) == 4);
    }
    /* commandes invalides */
    u8 mauvais = 99;
    assert(!tb_commande(&e, &mauvais, 1, r) && !tb_commande(&e, n, 0, r) && !tb_commande(&e, n, 2, r));
    /* sac de 7 */
    tb_commande(&e, n, 3, r);
    tb_etat s = e; s.sac = 0x7F;
    int vus = 0; for (int i = 0; i < 7; i++) vus |= 1 << tirer(&s);
    assert(vus == 0x7F);
    /* murs, puis 4 lignes d'un coup avec un I vertical */
    for (int i = 0; i < 20; i++) op(&e, TB_GAUCHE);
    assert(visibles(r + 12) == 4 && pleines(r + 12) == 8);
    tb_commande(&e, n, 3, r);
    for (int y = 16; y < 20; y++) for (int x = 0; x < 9; x++) ecrire(e.grille, x, y, 1);
    ecrire(e.grille, 0, 15, 5);
    e.piece = 0; e.rot = 0; e.lignes = 8;
    op(&e, TB_TOURNE); for (int i = 0; i < 9; i++) op(&e, TB_DROITE);
    u32 avant = e.score; op(&e, TB_CHUTE);
    assert(e.lignes == 12 && e.niveau == 1 && e.score - avant == 1200 + 2 * 16);
    assert(pleines(e.grille) == 1 && lire(e.grille, 0, 19) == 5);
    /* bonus : quadruple sur quadruple, combo, remise à zéro */
    for (int k = 0; k < 5; k++) {
        static const u32 gain[5] = {1200, 1200 + 600 + 50, 40 + 100, 0, 1200};
        tb_etat q; if (!k) tb_commande(&e, n, 3, r);
        memset(e.grille, 0, 100); int haut = k == 2 ? 19 : k == 3 ? 20 : 16;
        for (int y = haut; y < 20; y++) for (int x = 0; x < 9; x++) ecrire(e.grille, x, y, 1);
        e.piece = 0; e.rot = 1; e.x = 7; e.y = 0; e.lignes = e.niveau = 0; q = e;
        op(&e, TB_CHUTE); assert(e.score - q.score == gain[k] + 2 * 16);
        assert(e.combo == (k == 3 ? 0 : k == 4 ? 1 : k + 1) && e.chaine == (k < 2 ? k + 1 : k == 4));
    }
    /* le fantôme est là où la pièce tombe vraiment */
    for (int g = 0; g < 500; g++) {
        u8 prevu[200], avant[100];
        n[1] = g; tb_commande(&e, n, 3, r);
        for (int k = 0; k < 12 && !e.fini; k++) {
            op(&e, 1 + (g + k) % 3);
            /* sans la pièce en vol : fantôme entier, même si elle le recouvre */
            tb_etat f = e; while (libre(&f, f.rot, f.x, f.y + 1)) f.y++;
            memcpy(avant, e.grille, 100); poser(&f, avant, f.y, f.piece + 1);
            for (int i = 0; i < 200; i++) { prevu[i] = lire(r + 12, i % 10, i / 10); if (prevu[i] == TB_FANTOME) assert(lire(avant, i % 10, i / 10) && !lire(e.grille, i % 10, i / 10)); }
            u32 l = e.lignes; op(&e, TB_CHUTE);
            if (e.lignes == l) assert(!memcmp(avant, e.grille, 100));
        }
    }
    /* parties aléatoires : nombre de cases cohérent, pas de débordement, fin atteinte */
    u32 a = 12345; long coups = 0;
    for (int g = 0; g < 3000; g++) {
        n[1] = g; n[2] = g >> 8; memset(r, 0xA5, sizeof r);
        tb_commande(&e, n, 3, r);
        int c = 0;
        while (!e.fini) {
            a = a * 1103515245 + 12345;
            op(&e, 1 + (a >> 16) % 6);
            assert(pleines(e.grille) % 2 == 0);
            if (!e.fini) assert(visibles(r + 12) == pleines(e.grille) + 4 && pleines(r + 12) <= pleines(e.grille) + 8);
            assert(++c < 100000);
        }
        coups += c;
        for (int i = TB_REPONSE; i < TB_REPONSE + 8; i++) assert(r[i] == 0xA5);
    }
    printf("OK : 3000 parties, %ld coups, etat = %zu octets\n", coups, sizeof e);
}
