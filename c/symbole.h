#ifndef SYMBOLE_H
#define SYMBOLE_H

#include <stddef.h>
#include <stdint.h>

/* Chaque identificateur n'existe qu'en un exemplaire, jamais libere : deux
   noms sont egaux si et seulement si leurs pointeurs le sont. */
typedef struct Symbole {
    struct Symbole *suivant;
    uint32_t hachage;
    int natif;         /* groupe de natifs (interpreteur.c), -1 si pas encore cherche */
    int declarations;  /* nombre de declarations rencontrees par l'analyseur */
    char texte[];
} Symbole;

const char *symbole_interner(const char *s, size_t n);
static inline Symbole *symbole_de(const char *nom) { return (Symbole *)(nom - offsetof(Symbole, texte)); }

#endif
