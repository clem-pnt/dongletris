#ifndef TB_CLE_H
#define TB_CLE_H
#include "../puce/moteur.h"
/* Ouvre hciN. Renvoie un descripteur, ou -1 après avoir affiché la raison. */
int cle_debout(int n);
int cle_ouvrir(int n);
/* Vérifie que c'est une puce Realtek avec la version de firmware attendue. */
int cle_verifier(int fd);
/* Envoie une opération de jeu, sans attendre. Renvoie 0 en cas d'échec. */
int cle_envoyer(int fd, u8 op);
int cle_record(int fd, const u8 *r); /* P_RECORD et ses 4 octets */
/* Lit un paquet du jeu dans p (300 octets). Renvoie sa taille, 0 = autre chose,
 * -1 = clé débranchée. */
int cle_lire(int fd, u8 *p);
/* Attend un paquet du jeu, au plus 1 s. Renvoie sa taille ou 0. */
int cle_attendre(int fd, u8 *p);
#endif
