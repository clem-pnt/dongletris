/* Pont entre la fenêtre (pc/fenetre.py) et la puce.
 * Le jeu entier est dans puce/ : sur la vraie clé avec --cle, sinon simulé ici. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "cle.h"
#include "simu.h"

static int cle = -1;
static volatile sig_atomic_t stop;
static void arret(int s) { (void)s; stop = 1; }
static int envoyer(u8 op)
{
    if (cle >= 0) return cle_envoyer(cle, op);
    tb_pc(op);
    return 1;
}

/* Journal de la dernière partie, à côté du programme ou dans /var/log. Seulement avec la vraie clé. */
static FILE *log_f;
static char log_nom[512];
static void ouvrir_journal(void)
{
    ssize_t n = readlink("/proc/self/exe", log_nom, sizeof log_nom - 16);
    if (n <= 0) return;
    log_nom[n] = 0;
    if (!strncmp(log_nom, "/usr/", 5)) strcpy(log_nom, "/var/log/dongletris.log"); /* paquet */
    else strcpy(strrchr(log_nom, '/') + 1, "tetris.log");
    unlink(log_nom); /* jamais écrire à travers un lien : on tourne en root */
    int fd = open(log_nom, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (fd < 0) return;
    const char *u = getenv("SUDO_UID"), *g = getenv("SUDO_GID");
    if (u && g && fchown(fd, atoi(u), atoi(g))) { /* tant pis : reste à root */ }
    log_f = fdopen(fd, "w");
    if (log_f) setvbuf(log_f, 0, _IOLBF, 0);
}
__attribute__((format(printf, 1, 2))) static void noter(const char *f, ...)
{
    struct timespec t;
    char h[16];
    va_list a;
    if (!log_f) return;
    clock_gettime(CLOCK_REALTIME, &t);
    strftime(h, sizeof h, "%H:%M:%S", localtime(&t.tv_sec));
    fprintf(log_f, "%s.%03ld  ", h, t.tv_nsec / 1000000);
    va_start(a, f);
    vfprintf(log_f, f, a);
    va_end(a);
    fputc('\n', log_f);
}

/* Ouvre la clé et s'assure que Tetris y répond avant de jouer. */
static int brancher(int n)
{
    u8 p[300];
    if ((cle = cle_ouvrir(n)) < 0 || !cle_verifier(cle)) return 0;
    if (geteuid()) return fputs("Clé reconnue. Il faut sudo pour lui envoyer des commandes.\n", stderr), 0;
    if (!cle_envoyer(cle, P_ETAT) || !cle_attendre(cle, p) || p[2] != TB_VERSION)
        return fputs("Le firmware du jeu de la clé est absent ou d'une autre version.\n"
                     "Relance le jeu pour le charger.\n", stderr), 0;
    return 1;
}

/* ---- paquets de la puce ---- */

static u8 etat[TB_ENTETE];
static int recu_un, paquets, par_souris, par_fenetre;

/* Note dans le journal ce qui a changé. */
static void observer(const u8 *p)
{
    static const char *const ecrans[3] = {"menu", "commandes", "jeu"};
    if (!recu_un || p[4] >> 7 || (p[4] ^ etat[4]) & ~F_ETAT || p[5] != etat[5] || p[6] != etat[6] || memcmp(p + 8, etat + 8, 4)) {
        int plus = recu_un ? (u8)(p[6] - etat[6]) : 0;
        par_souris += plus;
        noter("puce : %s, score %u%s%s, souris %s%s%s", p[5] < 3 ? ecrans[p[5]] : "?", p[8] | p[9] << 8 | p[10] << 16 | (u32)p[11] << 24,
              p[5] == JEU && p[4] & F_PAUSE ? ", pause" : "", p[5] == JEU && p[4] & F_FINI ? ", perdu" : "",
              p[4] & F_PRISE ? "tenue par le jeu" : "rendue au PC", p[4] & F_SOURIS ? "" : " (pas encore vue)",
              plus ? ", action de la souris Bluetooth" : "");
    }
    memcpy(etat, p, TB_ENTETE);
    recu_un = 1;
    if (!(p[4] & F_ETAT)) paquets++;
}

/* Pont pour la fenêtre (pc/fenetre.py), qui tourne sans droits : elle envoie des
 * opérations d'un octet (P_RECORD : et 4 de plus), il renvoie chaque paquet précédé de sa taille. */
static void pont_sortie(const u8 *p, u32 n)
{
    u8 t[1 + TB_PAQUET];
    observer(p);
    t[0] = n;
    memcpy(t + 1, p, n);
    for (u32 i = 0; i <= n;) {
        ssize_t k = write(1, t + i, n + 1 - i);
        if (k > 0) i += k;
        else if (stop || errno != EINTR) { stop = 1; return; }
    }
}
static int pont(void)
{
    u8 rec[4];
    int reste = 0;
    const char *erreur = 0;
    signal(SIGINT, arret);
    signal(SIGTERM, arret);
    signal(SIGHUP, arret);
    signal(SIGPIPE, SIG_IGN);
    if (cle >= 0) ouvrir_journal();
    else tb_init(), simu_sortie = pont_sortie;
    noter("debut, version %d, fenetre", TB_VERSION);
    while (!stop && !erreur) {
        struct pollfd p[2] = {{0, POLLIN, 0}, {cle, POLLIN, 0}};
        if (poll(p, 2, cle < 0 ? (int)simu_avancer() : -1) <= 0) continue;
        if (p[1].revents) {
            u8 d[300];
            int l = cle_lire(cle, d);
            if (l < 0) erreur = "La clé ne répond plus.";
            if (l > 0 && l <= TB_PAQUET) pont_sortie(d, l);
        }
        if (p[0].revents) {
            u8 o[64];
            ssize_t n = read(0, o, sizeof o);
            if (n <= 0) break; /* fenêtre fermée */
            for (ssize_t i = 0; i < n && !erreur; i++) {
                if (reste) { /* octets du record */
                    rec[4 - reste] = o[i];
                    if (--reste) continue;
                    u32 v = rec[0] | rec[1] << 8 | rec[2] << 16 | (u32)rec[3] << 24;
                    noter("record rendu a la puce : %u", v);
                    if (cle < 0) tb_record(v);
                    else if (!cle_record(cle, rec)) erreur = "La clé ne répond plus.";
                    continue;
                }
                if (o[i] == P_RECORD) { reste = 4; continue; }
                if (o[i] == P_LACHER) noter("fenetre quittee : la souris est rendue");
                if (o[i] >= P_CLIC_G) noter("fenetre : clic ou molette (%d)", o[i] - P_CLIC_G), par_fenetre++;
                if (!envoyer(o[i])) erreur = "La clé ne répond plus.";
            }
        }
    }
    envoyer(P_FERMER);
    noter("fin : %s", erreur ? erreur : "fenetre fermee");
    noter("bilan : %d actions de la souris Bluetooth lues par la puce, %d clics venus de la fenetre, %d paquets d'ecran",
          par_souris, par_fenetre, paquets);
    if (erreur) return fprintf(stderr, "%s\n", erreur), 1;
    return 0;
}

int main(int argc, char **argv)
{
    int d;
    if (argc == 3 && !strcmp(argv[1], "--debout") && sscanf(argv[2], "hci%d", &d) == 1) return !cle_debout(d); /* allumée ? */
    int n = 0, verifier = argc > 1 && !strcmp(argv[1], "--verifier"); /* teste la clé sans jouer */
    if (argc < 2 || argc > 3 || (!verifier && strcmp(argv[1], "--pont")) || (argc == 3 && sscanf(argv[2], "hci%d", &n) != 1))
        return fputs("Usage : tetris --verifier | --pont [hci0]   (--pont seul : puce simulée)\n"
                     "Pour jouer : ./jouer.sh\n", stderr), 2;
    if ((verifier || argc == 3) && !brancher(n)) return 1;
    return verifier ? 0 : pont();
}
