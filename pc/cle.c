/* Dialogue avec la clé par une socket HCI brute du noyau Linux. */
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "cle.h"

#define PROTO_HCI 1
#define SOL_HCI_ 0
#define HCI_FILTRE 2
struct adresse { unsigned short famille, hci, canal; };
struct filtre { u32 types, evenements[2]; u16 opcode; };

int cle_ouvrir(int n)
{
    struct adresse a = {AF_BLUETOOTH, n, 0};
    /* Événements 0x0E (fin de commande) et 0xFF (constructeur, rangé au bit 63). */
    struct filtre f = {1u << 4, {1u << 0x0E, 1u << 31}, 0};
    int fd = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, PROTO_HCI);
    if (fd < 0 || setsockopt(fd, SOL_HCI_, HCI_FILTRE, &f, sizeof f) < 0 ||
        bind(fd, (struct sockaddr *)&a, sizeof a) < 0) {
        fprintf(stderr, "hci%d : %s\n", n, strerror(errno));
        if (fd >= 0) close(fd);
        return -1;
    }
    return fd;
}

/* Le noyau a-t-il fini de démarrer la clé ? (HCIGETDEVINFO, drapeaux UP et RUNNING) */
int cle_debout(int n)
{
    union { unsigned short numero; u8 o[128]; u32 m[32]; } d = {0}; /* hci_dev_info : 92 octets */
    int fd = socket(AF_BLUETOOTH, SOCK_RAW | SOCK_CLOEXEC, PROTO_HCI), ok;
    if (fd < 0) return 0;
    d.numero = n;
    ok = !ioctl(fd, _IOR('H', 211, int), &d) && (d.m[4] & 5) == 5;
    close(fd);
    return ok;
}

static long ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

static int emettre(int fd, u16 op, const u8 *par, u32 taille)
{
    u8 p[4 + 255] = {1, op & 255, op >> 8, taille};
    if (taille > 255) return 0;
    if (taille) memcpy(p + 4, par, taille);
    return write(fd, p, 4 + taille) == (ssize_t)(4 + taille);
}

/* Attend un événement au plus 1 s, avec un code et un contenu minimal donnés. */
static int attendre(int fd, u8 code, int decalage, const u8 *motif, u8 *donnees, u32 taille)
{
    long fin = ms() + 1000, reste;
    u8 p[300];
    while ((reste = fin - ms()) > 0) {
        struct pollfd q = {fd, POLLIN, 0};
        int r = poll(&q, 1, reste);
        if (r < 0 && errno != EINTR) return 0;
        if (r <= 0) continue;
        ssize_t n = read(fd, p, sizeof p);
        if (n <= 0) return 0;
        if (n < 3 + (ssize_t)taille || p[0] != 4 || p[1] != code || memcmp(p + 3 + decalage, motif, 2)) continue;
        memcpy(donnees, p + 3, taille);
        return 1;
    }
    return 0;
}

int cle_verifier(int fd)
{
    static const u8 op[2] = {0x01, 0x10}; /* lire la version */
    u8 d[12];
    if (!emettre(fd, 0x1001, 0, 0) || !attendre(fd, 0x0E, 1, op, d, sizeof d) || d[3]) {
        fprintf(stderr, "La clé ne donne pas sa version.\n");
        return 0;
    }
    int rev = d[5] | d[6] << 8, fab = d[8] | d[9] << 8, sub = d[10] | d[11] << 8;
    if (fab != 93 || rev != 0xDFC6 || sub != 0xD922) {
        fprintf(stderr, "Puce ou firmware non pris en charge (fabricant %d, version %04x%04x).\n", fab, rev, sub);
        return 0;
    }
    return 1;
}

int cle_envoyer(int fd, u8 op) { return emettre(fd, 0xFE22, &op, 1); }

int cle_record(int fd, const u8 *r)
{
    u8 p[5] = {P_RECORD, r[0], r[1], r[2], r[3]};
    return emettre(fd, 0xFE22, p, 5);
}

int cle_lire(int fd, u8 *d)
{
    u8 p[300];
    ssize_t n = read(fd, p, sizeof p);
    if (n <= 0) return n < 0 && errno == EINTR ? 0 : -1;
    n -= 3;
    if (n < TB_ENTETE || p[0] != 4 || p[1] != 0xFF || p[2] != n || p[3] != 'T' || p[4] != 'C') return 0;
    memcpy(d, p + 3, n);
    return n;
}

int cle_attendre(int fd, u8 *d)
{
    long fin = ms() + 1000, reste;
    while ((reste = fin - ms()) > 0) {
        struct pollfd q = {fd, POLLIN, 0};
        int r = poll(&q, 1, reste);
        if (r < 0 && errno != EINTR) return 0;
        if (r > 0 && (r = cle_lire(fd, d))) return r > 0 ? r : 0;
    }
    return 0;
}
