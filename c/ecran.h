#ifndef ECRAN_H
#define ECRAN_H

#include <stdint.h>

/* Fenetre du module dessin : Win32, X11 (charge a l'execution, sans
   dependance a la compilation du programme) ou page web. */

/* Codes des touches : lettres minuscules et chiffres en ASCII, puis : */
enum { TOUCHE_GAUCHE = 1, TOUCHE_DROITE, TOUCHE_HAUT, TOUCHE_BAS, TOUCHE_ESPACE, TOUCHE_ENTREE, TOUCHE_ECHAP, TOUCHE_MAX = 128 };

typedef struct {
    int ouvert;
    uint8_t enfoncees[TOUCHE_MAX]; /* tenues en ce moment */
    uint8_t frappees[TOUCHE_MAX];  /* appuyees depuis la derniere image */
    int souris_x, souris_y, clic, clic_bref;
} Ecran;

extern Ecran g_ecran;

/* NULL si la fenetre est ouverte, sinon la raison. */
const char *ecran_ouvrir(const char *titre, int largeur, int hauteur);
void ecran_montrer(const uint32_t *pixels, int largeur, int hauteur);
void ecran_evenements(void);
void ecran_fermer(void);
/* Attend pour ne pas depasser 60 images par seconde. */
void ecran_cadencer(void);

#endif
