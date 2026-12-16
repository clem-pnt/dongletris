/* Fausse clé au bout d'une paire de sockets : vérifie les trames HCI. */
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <sys/wait.h>
#include "../pc/cle.c"
#include "../pc/simu.h"

static int sortie;
static void repondre(const u8 *p, u32 n)
{
    u8 r[3 + TB_PAQUET] = {4, 0xFF, n};
    memcpy(r + 3, p, n);
    assert(write(sortie, r, n + 3) == (ssize_t)n + 3);
}
static void fausse_cle(int fd)
{
    u8 p[300];
    ssize_t n;
    sortie = fd;
    simu_sortie = repondre;
    tb_init();
    while ((n = read(fd, p, sizeof p)) > 0) {
        assert(p[0] == 1 && n == 4 + p[3]);
        int op = p[1] | p[2] << 8;
        if (op == 0x1001) {
            u8 v[] = {4, 0x0E, 12, 2, 1, 0x10, 0, 10, 0xC6, 0xDF, 10, 93, 0, 0x22, 0xD9};
            assert(write(fd, v, sizeof v) == sizeof v);
            continue;
        }
        assert(op == 0xFE22 && (p[3] == 1 || (p[3] == 5 && p[4] == P_RECORD)));
        u8 autre[] = {4, 0xFF, 2, 'X', 'Y'}, fini[] = {4, 0x0E, 4, 2, 0x22, 0xFE, 1};
        assert(write(fd, autre, sizeof autre) > 0); /* événement étranger à ignorer */
        if (p[3] == 5) tb_record(p[5] | p[6] << 8 | p[7] << 16 | (u32)p[8] << 24); else tb_pc(p[4]);
        assert(write(fd, fini, sizeof fini) > 0);
    }
    exit(0);
}
int main(void)
{
    int s[2], st;
    u8 a[300];
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, s));
    if (!fork()) { close(s[0]); fausse_cle(s[1]); }
    close(s[1]);
    assert(cle_verifier(s[0]));
    for (int i = 0; i < 2000; i++)
        assert(cle_envoyer(s[0], P_ETAT) && cle_attendre(s[0], a) == TB_ETAT && a[2] == TB_VERSION && a[4] & F_ETAT);
    assert(cle_envoyer(s[0], P_OUVRIR) && cle_attendre(s[0], a) > TB_ENTETE && a[3] == 0 && a[4] & F_PRISE);
    assert(cle_envoyer(s[0], 99) && !cle_attendre(s[0], a)); /* silence : abandon après 1 s */
    assert(cle_record(s[0], (u8[]){0x78, 0x56, 0x34, 0x12}) && cle_envoyer(s[0], P_ETAT) && cle_attendre(s[0], a) == TB_ETAT && !memcmp(a + 12, "\x78\x56\x34\x12", 4));
    close(s[0]);
    wait(&st);
    assert(!st);
    puts("OK : dialogue HCI");
}
