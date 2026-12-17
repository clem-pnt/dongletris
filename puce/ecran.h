#ifndef TB_ECRAN_H
#define TB_ECRAN_H
#include "moteur.h"
/* Ordres de dessin, pour une surface de 240 x 176 unités (un carré du jeu = 8).
 * Couleurs : numéro dans la palette ; O_CUR = celle donnée par le tampon.
 * m : mélange signé, +127 = blanc, -127 = noir. a : opacité. r, e : quarts d'unité.
 * Dans un motif, x y l h sont aussi en quarts d'unité, depuis le coin du tampon. */
enum {
    O_FOND = 1, /* c1 c2                    tout effacer, dégradé */
    O_RECT,     /* x y l h r c m1 m2 a      rectangle arrondi, dégradé vertical m1 -> m2 */
    O_CADRE,    /* x y l h r c m a e        contour d'épaisseur e */
    O_TEXTE,    /* x y t c n ...            t : taille, +0x40 centré, +0x80 gras */
    O_MOTIF,    /* numéro n ...             retient n octets d'ordres */
    O_TAMPON,   /* motif x y c */
    O_SERIE,    /* motif x y c nombre dx */
    O_CALQUE,   /* les ordres suivants vont dans un calque neuf, au-dessus du dessin... */
    O_FIN,      /* ...qui remplace l'ancien d'un coup */
    O_PALETTE,  /* n, puis n fois rouge vert bleu */
    O_SON,      /* timbre durée force n notes...  jouées à la suite ; durée d'une note en
                 * centièmes de seconde, note 69 = la 440 Hz, un demi-ton par unité */
    O_MUSIQUE,  /* timbre croche force base n notes...  une mesure, à enchaîner après la
                 * précédente du même timbre. Croche en centièmes de seconde. Note : durée
                 * en croches x 16 + demi-tons au-dessus de la base, 0 = silence.
                 * n = 0 : arrêter la musique */
    O_ANNONCE,  /* n lettres...  nom à diffuser en Bluetooth ; n = 0 : rien */
};
#define O_CUR 15
#define ECRAN_LARGEUR 240
#define ECRAN_HAUTEUR 176

/* Tout ce qui se voit. */
typedef struct {
    tb_etat e;
    u32 record;
    u8 ecran, choix, pause, prise, souris;
    u8 muet; /* 1 sans musique, 2 sans rien */
    u8 annonce; /* record diffusé autour de la clé ; éteint au départ */
} tb_vue;

void ecran_neuf(void);                /* le PC a tout perdu : on recommence */
void ecran_change(void);              /* le jeu a bougé : revoir tout le dessin */
void ecran_partie(void);              /* nouvelle partie : rien à animer depuis l'ancienne */
void ecran_lignes(const tb_etat *e);  /* des lignes viennent de disparaître */
/* Du moins au plus important : s'il y en a deux dans la même image, le dernier gagne. */
enum { SON_AUCUN, SON_BOUGE, SON_POSE, SON_LIGNE, SON_NIVEAU, SON_TETRIS, SON_PERDU };
void ecran_son(u32 son, u32 ton);     /* ton : demi-tons en plus */
void ecran_musique(u32 croche);       /* la mesure suivante ; 0 : silence */
/* Ajoute à p[n] les ordres qui tiennent avant max, renvoie la nouvelle taille.
 * Chaque appel avance les animations d'une image. *encore : il reste à dessiner. */
u32 ecran_image(const tb_vue *v, u8 *p, u32 n, u32 max, int *encore);
#endif
