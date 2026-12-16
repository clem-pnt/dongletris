/* Coeur de Tetris destiné à la puce : aucune libc, aucune allocation,
 * aucune variable globale modifiable. Tout l'état tient dans tb_etat. */
#ifndef TB_TETRIS_H
#define TB_TETRIS_H
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;

#define TB_L 10
#define TB_H 20

/* Opérations sur la partie. */
enum { TB_NOUVEAU, TB_GAUCHE, TB_DROITE, TB_TOURNE, TB_BAS, TB_CHUTE, TB_TIC, TB_LIRE };

/* Réponse, petit-boutiste :
 *  0 'T'  1 'B'  2 fini  3 pièce suivante (0-6)  4 niveau  5 zéro
 *  6-7 lignes  8-11 score  12-111 grille, 2 cases par octet (0 = vide, 1-7 = pièce, 8 = fantôme) */
#define TB_FANTOME 8
#define TB_REPONSE 112

typedef struct {
    u32 score, pleines; /* pleines : lignes complétées par le dernier coup, bit y */
    u16 lignes, alea;
    u8 sac, piece, rot, suivante, niveau, fini;
    s8 x, y;
    u8 posees; /* compteur de pièces posées */
    u8 combo;  /* pièces d'affilée qui ont complété des lignes */
    u8 chaine; /* quadruples d'affilée, sans autre ligne entre eux */
    u8 grille[TB_L * TB_H / 2];
} tb_etat;

/* Règles seules. TB_NOUVEAU est suivi de 2 octets de graine.
 * rep sert aux tests (TB_TESTS), 0 sinon. Renvoie 0 si la commande est invalide. */
u32 tb_forme(u32 piece, u32 rot);   /* carré 4x4, bit 15 = haut gauche */
int tb_fond(const tb_etat *e);       /* ligne où la pièce tomberait */
int tb_commande(tb_etat *e, const u8 *cmd, u32 taille, u8 *rep);
#endif
