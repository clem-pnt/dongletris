#ifndef TB_SIMU_H
#define TB_SIMU_H
#include "../puce/moteur.h"
/* La puce simulée sur le PC. */
extern void (*simu_sortie)(const u8 *p, u32 taille); /* reçoit chaque paquet */
long simu_avancer(void); /* déclenche les minuteurs échus ; ms avant le prochain, -1 si aucun */
long horloge_ms(void);
#endif
