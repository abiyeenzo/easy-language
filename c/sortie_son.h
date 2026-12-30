#ifndef SORTIE_SON_H
#define SORTIE_SON_H

#include <stddef.h>
#include <stdint.h>

#define SON_FREQUENCE 44100

/* Les echantillons ne sont pas copies : ils doivent rester en place. */
void sortie_son_jouer(const int16_t *echantillons, size_t nb, int boucle);
/* Met une note a la suite des autres ; 0 si la file est pleine. */
int sortie_son_note(double frequence, size_t nb);
void sortie_son_volume(double volume);
void sortie_son_arreter(void);
void sortie_son_attendre(void);

#endif
