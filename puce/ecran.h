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
};
#define O_CUR 15
#define ECRAN_LARGEUR 240
#define ECRAN_HAUTEUR 176

typedef struct {
    const tb_etat *e;
    u32 record;
    u8 ecran, choix, pause, prise, souris;
} tb_vue;

void ecran_neuf(void);                /* le PC a tout perdu : on recommence */
void ecran_partie(void);              /* nouvelle partie : rien à animer depuis l'ancienne */
void ecran_lignes(u32 pleines);       /* des lignes viennent de disparaître */
/* Ajoute à p[n] les ordres qui tiennent avant max, renvoie la nouvelle taille.
 * Chaque appel avance les animations d'une image. *encore : il reste à dessiner. */
u32 ecran_image(const tb_vue *v, u8 *p, u32 n, u32 max, int *encore);
#endif
