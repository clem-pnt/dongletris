/* Comportement complet de la puce, écran compris, sur un petit écran simulé. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#define TB_TESTS
#include "ref.c"
#include "../puce/tetris.c"
#include "../puce/ecran.c"
#include "../puce/moteur.c"
#define etat jeu.e
#define record jeu.record

/* Mini-écran : chaque unité de la surface retient une empreinte de ce qui l'a peinte. */
#define LA ECRAN_LARGEUR
#define HA ECRAN_HAUTEUR
typedef struct { int x, y, calque; char s[64]; } mot;
static u32 pix[HA][LA], palette_vue, motifs[8][2]; /* motifs : empreinte, et 1 si opaque */
static mot mots[64]; static int nb_mots, en_calque, nb_series;
static struct { int m, x, y, c; } calq[64]; static int nb_calq, eclats, flashs;
static int attendu = -1, perdre;
static u32 lus;
static int chante, tempo, mesures; static u32 partition;
static char annonce[32];
static int bruits, dernier_son; /* première note du dernier son */
static u8 der[TB_ENTETE], r[7];
static void peint_zone(int x, int y, int l, int h, u32 e, int opaque)
{
    assert(x >= 0 && y >= 0 && l > 0 && h > 0 && x + l <= LA && y + h <= HA);
    if (en_calque) return;
    for (int j = y; j < y + h; j++) for (int i = x; i < x + l; i++) pix[j][i] = opaque ? e : pix[j][i] * 31 + e;
    if (opaque) for (int k = 0; k < nb_mots; k++)
        if (!mots[k].calque && mots[k].x >= x && mots[k].x < x + l && mots[k].y >= y && mots[k].y < y + h) mots[k--] = mots[--nb_mots];
}
static void pose(int m, int x, int y, int c)
{
    assert(m < 6 && motifs[m][0] && c < O_CUR && palette_vue);
    if (en_calque) { assert(nb_calq < 64); calq[nb_calq].m = m; calq[nb_calq].x = x; calq[nb_calq].y = y; calq[nb_calq++].c = c; eclats += m == ECLAT; }
    peint_zone(x, y, m == ECLAT ? 2 : m == PETIT ? 5 : 8, m == ECLAT ? 2 : m == PETIT ? 5 : 8, motifs[m][0] + c * 977, m <= VIDE_B);
}
static u32 emp(const u8 *p, int n) { u32 h = 5; while (n--) h = h * 131 + *p++; return h ? h : 1; }
static void executer_ordres(const u8 *p, u32 n)
{
    for (u32 i = 0, t; i < n; i += t) {
        const u8 *q = p + i;
        switch (q[0]) {
        case O_FOND: t = 3; memset(pix, 0, sizeof pix); nb_mots = 0; assert(!en_calque); break;
        case O_RECT: t = 10; assert(q[6] < O_CUR); flashs += en_calque && q[6] == BLANC; peint_zone(q[1], q[2], q[3], q[4], emp(q, 10), q[9] == 255); break;
        case O_CADRE: t = 10; assert(q[6] < O_CUR && q[1] + q[3] <= LA && q[2] + q[4] <= HA);
            for (int y = q[2] + 4; y < q[2] + q[4] - 4; y++) pix[y][q[1]] = pix[y][q[1] + q[3] - 1] = emp(q, 10);
            break;
        case O_TEXTE: {
            int m = q[5], z = q[3] & 63, l = m * z * 5 / 8 + 1, x = q[3] & 0x40 ? q[1] - l / 2 : q[1];
            t = 6 + m; assert(m < 64 && q[4] < O_CUR && z);
            for (int k = 0; k < m; k++) assert(q[6 + k] >= ' ');
            peint_zone(x, q[2], l, z * 5 / 4 + 1, emp(q, t), 0);
            if (!m) break;
            assert(nb_mots < 64); mot *w = &mots[nb_mots++]; w->x = q[1]; w->y = q[2]; w->calque = en_calque; memcpy(w->s, q + 6, m); w->s[m] = 0; break; }
        case O_MOTIF: t = 3 + q[2]; assert(q[1] < 8 && q[2] % 10 == 0); motifs[q[1]][0] = emp(q, t); break;
        case O_TAMPON: t = 5; pose(q[1], q[2], q[3], q[4]); break;
        case O_SERIE: t = 7; nb_series++; for (int k = 0; k < q[5]; k++) pose(q[1], q[2] + k * q[6], q[3], q[4]); break;
        case O_CALQUE: t = 1; assert(!en_calque); en_calque = 1; nb_calq = eclats = flashs = 0;
            for (int k = 0; k < nb_mots; k++) if (mots[k].calque) mots[k--] = mots[--nb_mots];
            break;
        case O_FIN: t = 1; assert(en_calque); en_calque = 0; break;
        case O_PALETTE: t = 2 + 3 * q[1]; assert(q[1] < O_CUR); palette_vue = 1; break;
        case O_SON: t = 5 + q[4]; assert(!en_calque && q[1] < 3 && q[2] && q[4] && q[4] < 9); bruits++; dernier_son = q[5]; break;
        case O_MUSIQUE: { t = 6 + q[5]; int d = 0; assert(!en_calque && q[2] <= 24);
            for (int k = 0; k < q[5]; k++) d += q[6 + k] >> 4;
            assert(d == (q[5] ? 8 : 0) && (q[5] > 0) == (q[2] > 0)); chante = q[5] > 0; tempo = q[2];
            if (q[1] == 3) { mesures += chante; for (int k = 0; k < q[5]; k++) partition = partition * 31 + q[6 + k]; }
            break; }
        case O_ANNONCE: t = 2 + q[1]; assert(!en_calque && q[1] <= 24); memcpy(annonce, q + 2, q[1]); annonce[q[1]] = 0; break;
        default: t = 1; assert(!"ordre inconnu");
        }
        assert(i + t <= n);
    }
    assert(!en_calque); /* le calque n'est jamais coupé entre deux paquets */
}
static void lire_paquets(void)
{
    for (; lus < ref_nb; lus++) {
        u8 *p = ref_paquets[lus & 63]; u32 n = ref_tailles[lus & 63];
        assert(ref_nb - lus < 64 && n <= TB_PAQUET && p[0] == 'T' && p[1] == 'C' && p[2] == TB_VERSION);
        memcpy(der, p, TB_ENTETE);
        if (p[4] & F_ETAT) { assert(n == TB_ETAT); u32 rr; memcpy(&rr, p + 12, 4); assert(rr == record); continue; }
        if (perdre && !--perdre) continue;
        if (p[3] && p[3] != attendu) { attendu = -2; continue; }
        attendu = p[3] == 255 ? 1 : p[3] + 1;
        if (!p[3]) { palette_vue = nb_mots = 0; memset(motifs, 0, sizeof motifs); memset(pix, 0xEE, sizeof pix); }
        executer_ordres(p + TB_ENTETE, n - TB_ENTETE);
    }
}
static void sonner(int q) { assert(ref_ms[q]); ref_ms[q] = 0; tb_echeance(q); lire_paquets(); }
static void finir(void) { lire_paquets(); for (int i = 0; ref_ms[M_ECRAN]; i++) { assert(i < 90); sonner(M_ECRAN); } }
static void calme(void) { finir(); if (ref_ms[M_GARDE]) sonner(M_GARDE); finir(); }
static void pc(u8 op) { tb_pc(op); calme(); }
static void bt(int b, int mol) { r[0] = b; r[1] = 5; r[2] = r[3] = r[4] = 0; r[5] = mol; r[6] = 0; tb_souris(r); finir(); }
static void clic(int b) { bt(b, 0); calme(); bt(0, 0); calme(); }
static void cran(int s) { bt(0, s); calme(); }
static int voit(const char *s) { for (int k = 0; k < nb_mots; k++) if (strstr(mots[k].s, s)) return 1; return 0; }
static int exact(const char *s) { for (int k = 0; k < nb_mots; k++) if (!strcmp(mots[k].s, s)) return 1; return 0; }
static int choisi(const char *s) { for (int k = 0; k < nb_mots; k++) if (!strcmp(mots[k].s, s)) return pix[mots[k].y + 2][74] != pix[mots[k].y + 2][70]; return 0; }
#define PC(b, m) assert(r[0] == (b) && r[5] == (u8)(m) && r[1] == 5)
static void ouvrir(void) { attendu = -1; pc(P_OUVRIR); assert(choisi("Jouer") && !choisi("Quitter") && der[4] & F_PRISE); }

int main(void)
{
    tb_init();
    bt(1, 0); PC(1, 0); bt(0, 1); PC(0, 1); clic(2); assert(!ref_nb); /* pas ouvert : rien */
    tb_pc(6); tb_pc(0x30); tb_pc(0x28); tb_pc(99); assert(!ref_nb);   /* commandes réservées */
    pc(P_ETAT); assert(ref_nb == 1 && !(der[4] & F_SESSION));
    ouvrir(); assert(voit("lue par la puce") && exact("0"));
    tb_record(52); tb_record(7); ouvrir(); assert(exact("52")); record = 0; ouvrir();

    /* menu : la molette fait le tour, les clics ne vont pas au PC */
    cran(1); PC(0, 0); assert(choisi("Quitter")); cran(-1); cran(-1); assert(choisi("Commandes"));
    clic(1); PC(0, 0); assert(voit("tout de suite"));
    clic(2); assert(choisi("Commandes"));
    bt(0, -1); bt(0, -1); calme(); assert(choisi("Son : tout") && bruits && chante && ref_ms[M_MUSIQUE] == 1920);
    clic(1); assert(choisi("Son : bruitages") && !chante && !ref_ms[M_MUSIQUE]); clic(1); bruits = 0; assert(choisi("Son : aucun"));
    cran(1); cran(-1); assert(!bruits && !chante); clic(1); assert(choisi("Son : tout") && bruits == 1 && chante);
    /* l'air entier : 24 mesures, puis il recommence */
    u32 air1; for (int k = 0; mesures % 24; k++) { assert(k < 24); sonner(M_MUSIQUE); finir(); }
    partition = 0; for (int k = 0; k < 24; k++) sonner(M_MUSIQUE), finir();
    air1 = partition; partition = 0; for (int k = 0; k < 24; k++) sonner(M_MUSIQUE), finir();
    assert(partition == air1);
    /* annonce du record : éteinte au départ, 26 lettres au plus */
    assert(!annonce[0]); cran(-1); assert(choisi("Annonce radio : non")); clic(1); assert(choisi("Annonce radio : oui") && !strcmp(annonce + 6, " record 0") && voit("Nom diffus"));
    record = ~0u; pc(P_REDESSINE); assert(strlen(annonce) == 24); record = 0; clic(1); assert(!annonce[0] && choisi("Annonce radio : non")); clic(1);
    cran(-1); assert(choisi("Rendre la souris")); clic(1);
    assert(voit("Souris rendue") && !(der[4] & F_PRISE) && !chante && !ref_ms[M_MUSIQUE]);
    clic(1); bt(1, 0); PC(1, 0); bt(0, 3); PC(0, 3); assert(voit("Souris rendue"));  /* tout va au PC */
    pc(P_HAUT); assert(voit("Souris rendue")); pc(P_CLIC_G); assert(!voit("Souris rendue") && choisi("Rendre la souris"));
    cran(1); cran(1); cran(1); cran(1); assert(choisi("Jouer"));

    /* partie */
    clic(1); assert(voit("Suivante") && nb_series == 40 && nb_calq == 8 && calq[0].m == FANTOME && calq[4].m == BLOC && ref_ms[M_TIC] == 800 && chante); sonner(M_MUSIQUE); finir(); assert(tempo == 22 && ref_ms[M_MUSIQUE] == 1760);
    u8 av = der[6]; bt(3, 0); PC(0, 0); bt(3, 0); bt(0, 0); calme(); assert((u8)(der[6] - av) == 2);
    bt(4, -1); calme(); bt(0, 0); assert(der[8] == 0);                    /* cran parasite */
    bt(0, -1); u8 sc = der[8]; assert(sc); bt(0, -1); calme(); assert(der[8] == sc); /* un geste */
    sonner(M_TIC); finir(); assert(ref_ms[M_TIC] == 800);
    bt(2, 1); PC(0, 0); bt(2, 1); calme(); assert((der[4] & F_PAUSE && voit("reprendre")) && !ref_ms[M_TIC]); /* geste pas annulé */
    tb_echeance(M_TIC); finir(); assert((der[4] & F_PAUSE && voit("reprendre")));                  /* tic en retard */
    cran(1); assert(!(der[4] & F_PAUSE && voit("reprendre")) && ref_ms[M_TIC] == 800 && der[8] == sc);
    cran(1); clic(2); assert((der[4] & F_PAUSE && voit("reprendre")) && voit("Souris rendue"));
    pc(P_CLIC_D); assert((der[4] & F_PAUSE && voit("reprendre")) && !voit("Souris rendue")); cran(1); assert(!(der[4] & F_PAUSE && voit("reprendre")));
    pc(P_LACHER); assert((der[4] & F_PAUSE && voit("reprendre")) && voit("Souris rendue")); pc(P_CLIC_G); cran(1);

    /* PC figé : pause et souris rendue ; il revient */
    bt(1, 0); PC(0, 0); sonner(M_SESSION); bt(1, 0); PC(0, 0); bt(0, 0); bt(1, 0); PC(1, 0); bt(0, 0);
    assert(!ref_ms[M_TIC] && !ref_ms[M_ECRAN] && !ref_ms[M_MUSIQUE]);
    pc(P_PRESENT); assert((der[4] & F_PAUSE && voit("reprendre")) && voit("Souris rendue") && ref_ms[M_SESSION] == 3000); pc(P_CLIC_G); cran(1);

    /* paquet perdu, puis écran redemandé */
    perdre = 1; clic(4); clic(2); assert(attendu == -2); pc(P_REDESSINE); assert(attendu >= 0 && voit("Suivante"));

    /* défaite : les clics de la bagarre ne quittent pas l'écran, puis rejouer */
    while (!(der[4] & F_FINI)) { bt(0, -1); if (!(der[4] & F_FINI)) calme(); }
    bt(4, 0); bt(0, 0); bt(0, 1); finir(); assert(voit("Perdu !") && !chante); calme(); assert(record && atoi(annonce + 14) == (int)record);
    cran(1); assert(!voit("Perdu !") && ref_ms[M_TIC]); cran(1); clic(4); assert(choisi("Jouer") && !exact("0"));
    assert(!ref_ms[M_TIC]);

    /* déplacement animé : la pièce glisse jusqu'à sa case, le fantôme y est déjà */
    clic(1); int x0 = calq[4].x - calq[0].x; assert(!x0); bt(2, 0); assert(calq[4].x == calq[0].x);
    bt(0, 0); tb_souris((u8[7]){2}); lire_paquets(); assert(calq[4].x == calq[0].x - 4); finir(); assert(calq[4].x == calq[0].x); bt(0, 0);
    /* contre le mur gauche, position négative */
    etat.piece = 0; etat.rot = 1; etat.x = -1; etat.y = 3; pc(P_REDESSINE); for (int i = 0; i < 6; i++) clic(1);
    assert(etat.x < 0 && calq[4].x == GX && calq[0].x == GX);

    /* ligne complétée : éclair et éclats, puis cadre d'une autre couleur au niveau suivant */
    u32 bord = pix[80][11];
    for (int i = 0; i < 100; i++) etat.grille[i] = i >= 95 ? 0x11 : 0;
    ecrire(etat.grille, 9, 19, 0); etat.lignes = 9; etat.piece = 0; etat.rot = 1; etat.x = 7; etat.y = 0;
    tb_souris((u8[7]){0, 0, 0, 0, 0, 255, 0}); int ve = 0, vf = 0, im = 0;
    for (lire_paquets(); ref_ms[M_ECRAN]; im++) { assert(im < 90); sonner(M_ECRAN); ve = ve > eclats ? ve : eclats; vf = vf > flashs ? vf : flashs; }
    assert(ve == 5 && vf == 1 && im >= ECLAIR && !eclats && !flashs && pix[80][11] != bord && exact("1") && exact("10"));
    /* quatre lignes d'un coup : le pire calque tient dans un paquet (vérifié à l'envoi) */
    for (int i = 0; i < 100; i++) etat.grille[i] = i >= 80 ? 0x11 : 0;
    for (int y = 16; y < 20; y++) ecrire(etat.grille, 9, y, 0);
    calme(); etat.piece = 0; etat.rot = 1; etat.x = 7; etat.y = 0; tb_souris((u8[7]){0, 0, 0, 0, 0, 255, 0});
    for (ve = im = 0, lire_paquets(); ref_ms[M_ECRAN]; im++) { assert(im < 90); sonner(M_ECRAN); ve = ve > eclats ? ve : eclats; }
    assert(ve > 12 && etat.lignes == 14 && etat.combo == 2 && dernier_son == 60);
    /* encore un : les deux bonus s'affichent, puis disparaissent */
    calme(); for (int y = 16; y < 20; y++) for (int x = 0; x < 9; x++) ecrire(etat.grille, x, y, 1);
    etat.piece = 0; etat.rot = 1; etat.x = 7; etat.y = 0; tb_souris((u8[7]){0, 0, 0, 0, 0, 255, 0}); lire_paquets(); sonner(M_ECRAN);
    assert(voit("Quatre ! x2") && voit("Combo x3") && dernier_son == 63); finir(); assert(!voit("Quatre !") && !voit("Combo"));
    calme(); cran(1); clic(4); assert(choisi("Jouer"));

    /* l'écran incrémental est toujours égal à un écran neuf */
    srand(1);
    for (int i = 0; i < 20000; i++) {
        int a = rand() % 20;
        if (a < 12) bt(rand() % 8, rand() % 4 ? 0 : rand() % 3 - 1); else if (a < 14) tb_pc(P_CLIC_G + rand() % 5);
        else if (a == 14 && !(rand() % 20)) tb_pc(P_LACHER);
        else { int q = rand() % M_NB; if (q != M_SESSION && ref_ms[q]) sonner(q); }
        if (der[4] & F_QUITTER) { PC(r[0], r[5]); ouvrir(); }
        if (i % 50) continue;
        calme(); assert(attendu >= 0);
        static u32 a1[HA][LA]; memcpy(a1, pix, sizeof pix); int nm = nb_mots, nc = nb_calq;
        pc(P_REDESSINE); assert(nm == nb_mots && nc == nb_calq);
        for (int y = 0; y < HA; y++) for (int x = 0; x < LA; x++) if (a1[y][x] != pix[y][x]) { fprintf(stderr, "reste d'un ancien dessin en %d,%d, ecran %d\n", x, y, jeu.ecran); abort(); }
    }
    ouvrir(); cran(1); clic(1); assert(der[4] & F_QUITTER && !(der[4] & F_PRISE)); pc(P_PRESENT); assert(der[4] & F_QUITTER);
    bt(1, 0); PC(1, 0);
    puts("OK : menu, partie, pause, souris, écran");
}
