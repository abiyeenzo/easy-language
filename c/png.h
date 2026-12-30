#ifndef PNG_H
#define PNG_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define IMAGE_COTE_MAX 4096

/* Decode un PNG 8 bits non entrelace. Renvoie les pixels 0xAARRGGBB (a
   liberer avec free), ou NULL avec la raison dans *erreur. */
uint32_t *png_lire(const uint8_t *octets, size_t taille, int *largeur, int *hauteur, const char **erreur);

/* Ecrit des pixels 0xRRGGBB. Renvoie 0 si l'ecriture echoue. */
int png_ecrire(FILE *f, const uint32_t *pixels, int largeur, int hauteur);

#endif
