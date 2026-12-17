/* Plateforme factice : compare le moteur compilé sur PC à celui de la puce. */
#include <string.h>
#include "../puce/moteur.h"
u32 ref_horloge, ref_ms[M_NB], ref_nb, ref_tailles[64];
u8 ref_paquets[64][TB_PAQUET];
u32 pf_horloge(void) { return ref_horloge; }
u32 pf_adresse(void) { return 0x4C4124F0; } /* celle de l'image mémoire émulée */
u32 pf_hasard(void) { return ref_horloge; } /* même registre que l'horloge dans l'émulateur */
int pf_minuteur(int quel, u32 ms) { ref_ms[quel] = ms; return 1; }
void pf_envoyer(const u8 *p, u32 n) { memcpy(ref_paquets[ref_nb & 63], p, n); ref_tailles[ref_nb++ & 63] = n; }
u32 pf_verrouiller(void) { return 0; }
void pf_deverrouiller(u32 v) { (void)v; }
