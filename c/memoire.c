#include "memoire.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif

#include "environnement.h"
#include "erreur.h"

#ifdef GC_STRESS
#define SEUIL_MINIMAL 0
#else
/* Assez petit pour que les objets morts soient encore dans le cache quand on
   les libere : leur place est alors reutilisee aussitot. */
#ifndef SEUIL_MINIMAL
#define SEUIL_MINIMAL ((size_t)2 << 20)
#endif
#endif

Valeur *g_racines = NULL;
int g_nb_racines = 0;
size_t g_memoire_utilisee = 0;
size_t g_memoire_seuil = SEUIL_MINIMAL;
size_t g_memoire_max = 0;

static Objet *g_objets = NULL;
static Valeur *g_permanentes = NULL;
static int g_nb_permanentes = 0;

/* objets marques dont le contenu reste a parcourir */
static Objet **g_gris = NULL;
static size_t g_nb_gris = 0, g_capacite_gris = 0;

static void memoire_epuisee(void) {
    fflush(stdout);
    fprintf(stderr, "Erreur: memoire insuffisante\n");
    exit(1);
}

void *memoire_allouer(size_t taille) {
    void *p = malloc(taille ? taille : 1);
    if (!p) memoire_epuisee();
    return p;
}

void *memoire_reallouer(void *p, size_t taille) {
    p = realloc(p, taille ? taille : 1);
    if (!p) memoire_epuisee();
    return p;
}

size_t memoire_tampon_max(void) { return g_memoire_max ? g_memoire_max / 4 : TEXTE_MAX; }

void memoire_exiger_tampon(size_t octets, int ligne) {
    if (octets > memoire_tampon_max()) erreur_lever(ligne, "texte trop long");
}

char *memoire_dupliquer(const char *s) {
    size_t n = strlen(s) + 1;
    return memcpy(memoire_allouer(n), s, n);
}

/* Avec l'analyseur d'adresses, chaque bloc vient de malloc : il voit alors
   toute lecture d'un bloc rendu. */
#ifdef __SANITIZE_ADDRESS__
#define BLOC_MAX 0
#else
#define BLOC_MAX 512
#endif
#define PAS_BLOC 16
#define RESERVE ((size_t)64 << 10)

typedef struct Libre { struct Libre *suivant; } Libre;
static Libre *g_libres[512 / PAS_BLOC + 1];
static char *g_reserve = NULL;
static size_t g_reste = 0;

static __attribute__((noinline)) void *bloc_neuf(size_t taille) {
    if (g_reste < taille) {
        while (g_reste >= PAS_BLOC) { /* le bout de l'ancienne reserve sert aussi */
            size_t n = g_reste > BLOC_MAX ? BLOC_MAX : g_reste;
            Libre *l = (Libre *)(void *)g_reserve;
            l->suivant = g_libres[n / PAS_BLOC];
            g_libres[n / PAS_BLOC] = l;
            g_reserve += n;
            g_reste -= n;
        }
        g_reserve = malloc(RESERVE);
        if (!g_reserve) { g_reste = 0; return NULL; }
        g_reste = RESERVE;
    }
    void *p = g_reserve;
    g_reserve += taille;
    g_reste -= taille;
    return p;
}

static inline void *bloc_prendre(size_t taille) {
    if (taille > BLOC_MAX || taille == 0) return malloc(taille ? taille : 1);
    size_t rang = (taille + PAS_BLOC - 1) / PAS_BLOC;
    Libre *l = g_libres[rang];
    if (!l) return bloc_neuf(rang * PAS_BLOC);
    g_libres[rang] = l->suivant;
    return l;
}

void *memoire_bloc(size_t taille) {
    void *p = bloc_prendre(taille);
    if (!p) memoire_epuisee();
    return p;
}

inline void memoire_rendre(void *p, size_t taille) {
    if (!p) return;
    if (taille > BLOC_MAX || taille == 0) { free(p); return; }
    size_t rang = (taille + PAS_BLOC - 1) / PAS_BLOC;
    ((Libre *)p)->suivant = g_libres[rang];
    g_libres[rang] = p;
}

void *memoire_agrandir(void *p, size_t avant, size_t apres) {
    if (p && avant > BLOC_MAX && apres > BLOC_MAX) return memoire_reallouer(p, apres);
    void *neuf = memoire_bloc(apres);
    if (p) memcpy(neuf, p, avant < apres ? avant : apres);
    memoire_rendre(p, avant);
    return neuf;
}

void memoire_initialiser(void) {
#ifdef __GLIBC__
    /* garde les gros blocs rendus au lieu de les redemander au systeme */
    mallopt(M_MMAP_THRESHOLD, 32 << 20);
    mallopt(M_TRIM_THRESHOLD, 64 << 20);
#endif
    if (!g_racines) g_racines = memoire_allouer(sizeof(Valeur) * RACINES_MAX);
}

void memoire_pile_racines_pleine(void) {
    erreur_lever(0, "expression ou appels trop imbriques (recursion infinie ?)");
}

void memoire_racine_permanente(Valeur v) {
    g_permanentes = memoire_reallouer(g_permanentes, sizeof(Valeur) * (size_t)(g_nb_permanentes + 1));
    g_permanentes[g_nb_permanentes++] = v;
}

static void chainer(Objet *o, TypeObjet type) {
    o->type = (unsigned char)type;
    o->marque = 0;
    o->permanent = 0;
    o->seul = 0;
    o->en_affichage = 0;
    o->suivant = g_objets;
    g_objets = o;
}

void *memoire_objet(TypeObjet type, size_t taille) {
    if (g_memoire_max && taille > g_memoire_max) erreur_lever(0, "trop de memoire utilisee (mode protege)");
    Objet *o = bloc_prendre(taille);
    if (!o) erreur_lever(0, "memoire insuffisante");
    chainer(o, type);
    g_memoire_utilisee += taille;
    return o;
}

void memoire_compter(long long octets) {
    g_memoire_utilisee = (size_t)((long long)g_memoire_utilisee + octets);
}

static size_t taille_environnement(Environnement *env) {
    return sizeof(Environnement) + (size_t)env->capacite * (sizeof(char *) + sizeof(Valeur));
}

void memoire_suivre_environnement(Environnement *env) {
    chainer(&env->objet, O_ENVIRONNEMENT);
    env->taille_suivie = taille_environnement(env);
    g_memoire_utilisee += env->taille_suivie;
}

static void griser(Objet *o) {
    if (o->marque || o->permanent) return;
    o->marque = 1;
    if (o->type == O_TEXTE) return;
    if (g_nb_gris >= g_capacite_gris) {
        g_capacite_gris = g_capacite_gris ? g_capacite_gris * 2 : 256;
        g_gris = memoire_reallouer(g_gris, sizeof(Objet *) * g_capacite_gris);
    }
    g_gris[g_nb_gris++] = o;
}

void memoire_marquer(Valeur v) {
    switch (v.type) {
        case V_TEXTE: griser(&texte_entete(v.comme.texte)->objet); break;
        case V_LISTE: griser(&v.comme.liste->objet); break;
        case V_DICO: griser(&v.comme.dico->objet); break;
        case V_FONCTION: griser(&v.comme.fonction->objet); break;
        case V_CLASSE: griser(&v.comme.classe->objet); break;
        case V_OBJET: griser(&v.comme.instance->objet); break;
        default: break; /* les modules vivent aussi longtemps que le programme */
    }
}

void memoire_marquer_environnement(Environnement *env) {
    if (env && env->capture) griser(&env->objet);
}

static void marquer_membres(Membres *m) {
    for (int i = 0; i < m->compte; i++) memoire_marquer(m->valeurs[i]);
}

static void liberer_membres(Membres *m) {
    g_memoire_utilisee -= (sizeof(char *) + sizeof(Valeur)) * (size_t)m->capacite;
    memoire_rendre(m->noms, sizeof(char *) * (size_t)m->capacite);
    memoire_rendre(m->valeurs, sizeof(Valeur) * (size_t)m->capacite);
}

static void parcourir(Objet *o) {
    switch ((TypeObjet)o->type) {
        case O_TEXTE: break;
        case O_LISTE: {
            Liste *l = (Liste *)o;
            for (int i = 0; i < l->compte; i++) memoire_marquer(l->elements[i]);
            break;
        }
        case O_DICO: {
            Dico *d = (Dico *)o;
            for (int i = 0; i < d->utilisees; i++) {
                if (!d->entrees[i].presente) continue;
                memoire_marquer(d->entrees[i].cle);
                memoire_marquer(d->entrees[i].valeur);
            }
            break;
        }
        case O_CLASSE:
            if (((Classe *)o)->parent) griser(&((Classe *)o)->parent->objet);
            marquer_membres(&((Classe *)o)->methodes);
            break;
        case O_INSTANCE:
            griser(&((Instance *)o)->classe->objet);
            marquer_membres(&((Instance *)o)->champs);
            break;
        case O_FONCTION: memoire_marquer_environnement(((FonctionVal *)o)->env_definition); break;
        case O_ENVIRONNEMENT: {
            Environnement *env = (Environnement *)o;
            for (int i = 0; i < env->compte; i++) memoire_marquer(env->valeurs[i]);
            memoire_marquer_environnement(env->parent);
            break;
        }
    }
}

static void liberer(Objet *o) {
    size_t taille = 0;
    switch ((TypeObjet)o->type) {
        case O_TEXTE: taille = sizeof(Texte) + ((Texte *)o)->capacite + 1; break;
        case O_LISTE: {
            Liste *l = (Liste *)o;
            size_t place = sizeof(Valeur) * ((size_t)l->capacite + (size_t)l->perdus);
            if (l->elements) memoire_rendre(l->elements - l->perdus, place);
            g_memoire_utilisee -= place;
            taille = sizeof(Liste);
            break;
        }
        case O_DICO: {
            Dico *d = (Dico *)o;
            size_t entrees = sizeof(EntreeDico) * (size_t)d->capacite, index = sizeof(int) * (size_t)d->taille_index;
            memoire_rendre(d->entrees, entrees);
            memoire_rendre(d->index, index);
            g_memoire_utilisee -= entrees + index;
            taille = sizeof(Dico);
            break;
        }
        case O_CLASSE:
            liberer_membres(&((Classe *)o)->methodes);
            taille = sizeof(Classe);
            break;
        case O_INSTANCE:
            liberer_membres(&((Instance *)o)->champs);
            taille = sizeof(Instance);
            break;
        case O_FONCTION: taille = sizeof(FonctionVal); break;
        case O_ENVIRONNEMENT:
            g_memoire_utilisee -= ((Environnement *)o)->taille_suivie;
            environnement_recycler((Environnement *)o);
            return;
    }
    g_memoire_utilisee -= taille;
    memoire_rendre(o, taille);
}

void memoire_ramasser(void) {
    texte_oublier_position();
    for (int i = 0; i < g_nb_racines; i++) memoire_marquer(g_racines[i]);
    for (int i = 0; i < g_nb_permanentes; i++) memoire_marquer(g_permanentes[i]);
    environnement_marquer_racines();
    while (g_nb_gris > 0) parcourir(g_gris[--g_nb_gris]);

    Objet **lien = &g_objets;
    while (*lien) {
        Objet *o = *lien;
        if (o->marque) {
            o->marque = 0;
            lien = &o->suivant;
        } else {
            *lien = o->suivant;
            liberer(o);
        }
    }
#ifndef GC_STRESS
    /* parcourir la pile coute aussi : ne pas y revenir pour presque rien */
    g_memoire_seuil = g_memoire_utilisee * 2 + sizeof(Valeur) * (size_t)g_nb_racines;
    if (g_memoire_seuil < SEUIL_MINIMAL) g_memoire_seuil = SEUIL_MINIMAL;
    if (g_memoire_max && g_memoire_seuil > g_memoire_max) g_memoire_seuil = g_memoire_max;
#endif
    if (g_memoire_max && g_memoire_utilisee > g_memoire_max) erreur_lever(0, "trop de memoire utilisee (mode protege)");
}
