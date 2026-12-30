#ifndef ENVIRONNEMENT_H
#define ENVIRONNEMENT_H

#include "valeur.h"

/* Une portee. Les noms sont des symboles internes (symbole.h), compares
   par pointeur. */
struct Environnement {
    Objet objet; /* utilise seulement si capture */
    const char **noms;
    Valeur *valeurs;
    int compte;
    int capacite;
    int capture;
    size_t taille_suivie;
    Environnement *parent;
};

/* Portee temporaire (bloc, tour de boucle, appel). Creation et destruction
   suivent un ordre de pile. */
Environnement *environnement_creer(Environnement *parent);
void environnement_detruire(Environnement *env);
/* Portee qui dure tout le programme : globales et modules. */
Environnement *environnement_creer_permanent(void);

/* A appeler quand une fonction est definie dans env : la portee et ses
   parentes survivent alors a leur bloc, et c'est le ramasse-miettes qui
   les libere. */
void environnement_capturer(Environnement *env);

void environnement_definir(Environnement *env, const char *nom, Valeur v);
/* Ajoute sans verifier les doublons (parametres d'un appel). */
void environnement_ajouter(Environnement *env, const char *nom, Valeur v);
/* Emplacement de la variable, ou NULL. Valable jusqu'a la prochaine definition. */
Valeur *environnement_chercher(Environnement *env, const char *nom);
/* Meme recherche, en retenant la position trouvee (a initialiser a -1). */
Valeur *environnement_chercher_cache_lent(Environnement *env, const char *nom, int *niveau, int *indice);
static inline Valeur *environnement_chercher_cache(Environnement *env, const char *nom, int *niveau, int *indice) {
    if (*niveau == 0 && *indice < env->compte && env->noms[*indice] == nom) return &env->valeurs[*indice];
    return environnement_chercher_cache_lent(env, nom, niveau, indice);
}

/* Retour a une profondeur anterieure apres une erreur interceptee. */
int environnement_profondeur(void);
void environnement_retablir(int profondeur);

/* Reserves a memoire.c */
void environnement_recycler(Environnement *env);
void environnement_marquer_racines(void);

#endif
