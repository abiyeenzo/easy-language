#include "environnement.h"

#include <stdlib.h>
#include <string.h>

#include "memoire.h"
#include "symbole.h"

typedef struct { Environnement **elements; int compte, capacite; } Pile;

static Pile g_libres;     /* portees pretes a resservir, tableaux compris */
static Pile g_actives;    /* portees en cours d'execution */
static Pile g_permanents;

static void empiler(Pile *p, Environnement *env) {
    if (p->compte >= p->capacite) {
        p->capacite = p->capacite ? p->capacite * 2 : 64;
        p->elements = memoire_reallouer(p->elements, sizeof(Environnement *) * (size_t)p->capacite);
    }
    p->elements[p->compte++] = env;
}

static Environnement *obtenir_libre(Environnement *parent) {
    Environnement *env;
    if (g_libres.compte > 0) {
        env = g_libres.elements[--g_libres.compte];
    } else {
        env = memoire_allouer(sizeof(Environnement));
        env->capacite = 8;
        env->noms = memoire_allouer(sizeof(char *) * (size_t)env->capacite);
        env->valeurs = memoire_allouer(sizeof(Valeur) * (size_t)env->capacite);
    }
    env->compte = 0;
    env->capture = 0;
    env->parent = parent;
    return env;
}

Environnement *environnement_creer(Environnement *parent) {
    Environnement *env = obtenir_libre(parent);
    empiler(&g_actives, env);
    return env;
}

Environnement *environnement_creer_permanent(void) {
    Environnement *env = obtenir_libre(NULL);
    empiler(&g_permanents, env);
    return env;
}

void environnement_recycler(Environnement *env) { empiler(&g_libres, env); }

void environnement_detruire(Environnement *env) {
    g_actives.compte--;
    if (!env->capture) environnement_recycler(env);
}

void environnement_capturer(Environnement *env) {
    /* la racine est toujours une portee permanente, sans parent */
    for (; env->parent && !env->capture; env = env->parent) {
        env->capture = 1;
        memoire_suivre_environnement(env);
    }
}

int environnement_profondeur(void) { return g_actives.compte; }

void environnement_retablir(int profondeur) {
    while (g_actives.compte > profondeur) environnement_detruire(g_actives.elements[g_actives.compte - 1]);
}

void environnement_marquer_racines(void) {
    for (int i = 0; i < g_permanents.compte; i++) {
        Environnement *env = g_permanents.elements[i];
        for (int k = 0; k < env->compte; k++) memoire_marquer(env->valeurs[k]);
    }
    for (int i = 0; i < g_actives.compte; i++) {
        Environnement *env = g_actives.elements[i];
        if (env->capture) { memoire_marquer_environnement(env); continue; }
        for (int k = 0; k < env->compte; k++) memoire_marquer(env->valeurs[k]);
        memoire_marquer_environnement(env->parent);
    }
}

static int trouver_local(Environnement *env, const char *nom) {
    for (int i = 0; i < env->compte; i++) {
        if (env->noms[i] == nom) return i;
    }
    return -1;
}

void environnement_ajouter(Environnement *env, const char *nom, Valeur v) {
    if (env->compte >= env->capacite) {
        env->capacite *= 2;
        env->noms = memoire_reallouer(env->noms, sizeof(char *) * (size_t)env->capacite);
        env->valeurs = memoire_reallouer(env->valeurs, sizeof(Valeur) * (size_t)env->capacite);
    }
    env->noms[env->compte] = nom;
    env->valeurs[env->compte] = v;
    env->compte++;
}

void environnement_definir(Environnement *env, const char *nom, Valeur v) {
    int i = trouver_local(env, nom);
    if (i >= 0) env->valeurs[i] = v;
    else environnement_ajouter(env, nom, v);
}

Valeur *environnement_chercher(Environnement *env, const char *nom) {
    for (; env; env = env->parent) {
        int i = trouver_local(env, nom);
        if (i >= 0) return &env->valeurs[i];
    }
    return NULL;
}

Valeur *environnement_chercher_cache_lent(Environnement *env, const char *nom, int *niveau, int *indice) {
    if (*niveau >= 0) {
        /* Une portee plus proche a pu declarer le meme nom depuis que la
           position a ete retenue. Un nom declare une seule fois dans tout
           le programme n'a pas ce risque. */
        int masquage_possible = symbole_de(nom)->declarations > 1;
        Environnement *e = env;
        int k = *niveau;
        for (; k > 0 && e; k--, e = e->parent) {
            if (masquage_possible && trouver_local(e, nom) >= 0) break;
        }
        if (k == 0 && e && *indice < e->compte && e->noms[*indice] == nom) return &e->valeurs[*indice];
    }
    int n = 0;
    for (; env; env = env->parent, n++) {
        int i = trouver_local(env, nom);
        if (i >= 0) {
            *niveau = n;
            *indice = i;
            return &env->valeurs[i];
        }
    }
    return NULL;
}
