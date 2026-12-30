#ifndef CONSEIL_H
#define CONSEIL_H

#include <stddef.h>

/* Cherche une correction de cette ligne, refusee par l'analyseur. Renvoie NULL,
   ou la ligne corrigee (a liberer) : elle a ete verifiee par l'analyseur. */
char *conseil_ligne(const char *ligne, size_t n);
/* Equivalent en francais d'un mot d'un autre langage (print, if...), ou NULL. */
const char *conseil_mot(const char *mot, size_t n);

#endif
