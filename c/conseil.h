#ifndef CONSEIL_H
#define CONSEIL_H

#include <stddef.h>

/* Cherche une correction de cette ligne, refusee par l'analyseur. Renvoie NULL,
   ou la ligne corrigee (a liberer) : elle a ete verifiee par l'analyseur. */
char *conseil_ligne(const char *ligne, size_t n);
/* Cherche les fautes d'ecriture d'un programme sans l'executer. Apres une faute
   qui a une correction sure, la recherche continue avec la ligne corrigee.
   Renvoie le nombre de fautes ; `conseil` peut etre NULL. */
int conseil_verifier(const char *source, void (*dire)(int ligne, const char *message, const char *conseil));
/* Dit ce que change `conseil`, quand le message de l'analyseur est trop vague
   ("fin de ligne attendue", "'alors' attendu"). Renvoie un texte a liberer, ou NULL. */
char *conseil_raison(const char *message, const char *ligne, size_t n, const char *conseil);
/* Equivalent en francais d'un mot d'un autre langage (print, if...), ou NULL. */
const char *conseil_mot(const char *mot, size_t n);

#endif
