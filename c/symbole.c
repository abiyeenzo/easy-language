#include "symbole.h"

#include <stdlib.h>
#include <string.h>

#include "memoire.h"

static Symbole **g_table = NULL;
static size_t g_taille = 0, g_compte = 0;

static void agrandir(void) {
    size_t taille = g_taille ? g_taille * 2 : 256;
    Symbole **table = memoire_allouer(sizeof(Symbole *) * taille);
    for (size_t i = 0; i < taille; i++) table[i] = NULL;
    for (size_t i = 0; i < g_taille; i++) {
        Symbole *s = g_table[i];
        while (s) {
            Symbole *suivant = s->suivant;
            s->suivant = table[s->hachage & (taille - 1)];
            table[s->hachage & (taille - 1)] = s;
            s = suivant;
        }
    }
    free(g_table);
    g_table = table;
    g_taille = taille;
}

const char *symbole_interner(const char *s, size_t n) {
    if (g_compte >= g_taille) agrandir();
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    for (Symbole *x = g_table[h & (g_taille - 1)]; x; x = x->suivant) {
        if (x->hachage == h && strlen(x->texte) == n && memcmp(x->texte, s, n) == 0) return x->texte;
    }
    Symbole *x = memoire_allouer(sizeof(Symbole) + n + 1);
    x->hachage = h;
    x->natif = -1;
    x->declarations = 0;
    memcpy(x->texte, s, n);
    x->texte[n] = '\0';
    x->suivant = g_table[h & (g_taille - 1)];
    g_table[h & (g_taille - 1)] = x;
    g_compte++;
    return x->texte;
}
