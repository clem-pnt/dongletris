#ifndef TB_MOTEUR_H
#define TB_MOTEUR_H
#include "tetris.h"
/* Tout le programme : menu, partie, pause, dessin, animations. Même code sur la puce et
 * sur le PC. Le PC exécute les ordres de dessin reçus et transmet les clics. */

/* Commandes du PC */
enum { P_ETAT = 0x10, P_OUVRIR, P_PRESENT, P_FERMER, P_REDESSINE, P_LACHER,
       P_RECORD, /* suivi du record sur 4 octets, voir tb_record */
       P_CLIC_G = 0x20, P_CLIC_D, P_CLIC_M, P_HAUT, P_BAS };

/* Paquet vers le PC :
 *  0 'T'  1 'C'  2 version  3 numéro  4 drapeaux  5 écran  6 actions de la souris Bluetooth
 *  7 zéro  8-11 score  12... ordres de dessin (ecran.h), toujours entiers
 * Numéro 0 : début d'un écran neuf ; ensuite 1 à 255 puis 1. Un trou = P_REDESSINE.
 * F_ETAT : simple réponse à P_ETAT ou P_PRESENT, sans ordre ni numéro ; 12-15 record. */
#define TB_VERSION 16
#define TB_ENTETE 12
#define TB_ETAT 16
#define TB_PAQUET 240 /* la ROM envoie elle-même des événements de 248 octets */
enum { F_QUITTER = 1, F_SOURIS = 2, F_PRISE = 4, F_PAUSE = 8, F_FINI = 16, F_ETAT = 32, F_SESSION = 64 };
enum { MENU, AIDE, JEU };
#define TB_IMAGE_MS 20 /* entre deux paquets ; les minuteurs vont par 10 ms */

/* Sans P_PRESENT pendant ce délai, la puce met en pause et rend la souris au PC. */
#define TB_SESSION_MS 3000

enum { M_TIC, M_GARDE, M_SESSION, M_ECRAN, M_MUSIQUE, M_NB };
void tb_init(void);
void tb_pc(u8 op);           /* commande du PC ; les autres valeurs sont ignorées */
void tb_record(u32 r);       /* record gardé par le PC : repris s'il est meilleur */
void tb_echeance(int quel);  /* un minuteur est arrivé au bout */
/* Rapport de la souris (7 octets : boutons, X et Y sur 16 bits, molette, 0), avant son
 * envoi au PC. Si le jeu tient la souris, clics et molette sont effacés du rapport. */
void tb_souris(u8 *r);

/* Fourni par la plateforme : */
u32 pf_horloge(void);                      /* compteur matériel libre */
u32 pf_adresse(void);                      /* propre à chaque clé */
u32 pf_hasard(void);                       /* générateur de hasard matériel */
int pf_minuteur(int quel, u32 ms);         /* (re)lance une fois ; 0 = arrêter. 0 si échec */
void pf_envoyer(const u8 *p, u32 taille);
u32 pf_verrouiller(void);                  /* coupe les interruptions, renvoie l'état d'avant */
void pf_deverrouiller(u32 avant);
#endif
