#ifndef UTF8_H
#define UTF8_H

#include <stddef.h>
#include <stdint.h>

/* Un octet qui n'appartient a aucune sequence valide compte pour un
   caractere : aucune fonction n'echoue sur un fichier mal encode. */

/* Lit un caractere, renvoie le nombre d'octets consommes (n > 0 requis).
   *code vaut -1 pour un octet invalide. */
int utf8_lire(const char *s, size_t n, int32_t *code);
int utf8_ecrire(int32_t code, char dehors[4]);
size_t utf8_compter(const char *s, size_t n);
/* Position en octets du caractere d'indice donne. */
size_t utf8_decalage(const char *s, size_t n, size_t indice);

int32_t utf8_majuscule(int32_t code);
int32_t utf8_minuscule(int32_t code);
/* Lettre non ASCII utilisable dans un nom de variable. */
int utf8_est_lettre(int32_t code);

#endif
