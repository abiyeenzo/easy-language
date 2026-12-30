#ifndef ERREUR_H
#define ERREUR_H

#include <setjmp.h>

#include "valeur.h"

/* Un fichier source, garde en memoire pour citer la ligne fautive. */
struct Source {
    const char *chemin;
    const char *texte;
    int systeme; /* bibliotheque standard : on montre plutot la ligne de l'appelant */
};

/* Appels de fonctions en cours, chaines sur la pile C. */
typedef struct Appel {
    const char *nom;
    int ligne;
    Source *source;
    struct Appel *precedent;
} Appel;

/* Point de reprise d'une erreur interceptee (essaie/attrape, console). */
typedef struct Essai {
    jmp_buf saut;
    struct Essai *precedent;
    char *message; /* a liberer par celui qui intercepte */
    int ligne;
} Essai;

extern Source *g_source;
extern Appel *g_appels;
extern Essai *g_essai;
extern int g_ligne;

Source *source_creer(const char *chemin, const char *texte, int systeme);

/* Reprend au dernier Essai, ou affiche l'erreur et quitte (code 1).
   ligne <= 0 : ligne de l'instruction en cours. */
_Noreturn void erreur_lever(int ligne, const char *msg);
/* Erreur d'ecriture du programme : l'affichage propose une ligne corrigee. */
_Noreturn void erreur_ecriture(int ligne, const char *msg);
_Noreturn void erreur_ecriture_f(int ligne, const char *format, ...) __attribute__((format(printf, 2, 3)));
_Noreturn void erreur_levee_f(int ligne, const char *format, ...) __attribute__((format(printf, 2, 3)));
/* Affiche une erreur interceptee comme si elle ne l'avait pas ete. */
void erreur_afficher(int ligne, const char *msg);

/* Limite la recursion avant que la pile C ne deborde. */
void pile_initialiser(void);
extern char *g_pile_base;
extern size_t g_pile_limite;
_Noreturn void pile_epuisee(int ligne);
static inline void pile_verifier(int ligne) {
    char *ici = (char *)__builtin_frame_address(0);
    size_t usage = ici < g_pile_base ? (size_t)(g_pile_base - ici) : (size_t)(ici - g_pile_base);
    if (__builtin_expect(usage > g_pile_limite, 0)) pile_epuisee(ligne);
}

#endif
