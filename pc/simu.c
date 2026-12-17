/* La puce vue par le moteur, quand on joue sans la clé. */
#include <time.h>
#include <unistd.h>
#include "simu.h"

void (*simu_sortie)(const u8 *p, u32 taille);
static long echeances[M_NB]; /* 0 : arrêté */

long horloge_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}
long simu_avancer(void)
{
    long proche = -1;
    for (int i = 0; i < M_NB; i++)
        if (echeances[i] && echeances[i] <= horloge_ms()) {
            echeances[i] = 0;
            tb_echeance(i);
        }
    for (int i = 0; i < M_NB; i++) {
        if (!echeances[i]) continue;
        long r = echeances[i] - horloge_ms();
        if (r < 0) r = 0;
        if (proche < 0 || r < proche) proche = r;
    }
    return proche;
}
u32 pf_horloge(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_nsec / 1000 + t.tv_sec * 1000000u;
}
u32 pf_adresse(void) { return 1; }
u32 pf_hasard(void) { u32 h = 0; if (getentropy(&h, sizeof h)) h = pf_horloge(); return h; }
int pf_minuteur(int quel, u32 ms) { echeances[quel] = ms ? horloge_ms() + (long)ms : 0; return 1; }
void pf_envoyer(const u8 *p, u32 taille) { if (simu_sortie) simu_sortie(p, taille); }
u32 pf_verrouiller(void) { return 0; }
void pf_deverrouiller(u32 avant) { (void)avant; }
