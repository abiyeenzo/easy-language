#include "valeur.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "erreur.h"
#include "memoire.h"
#include "utf8.h"

#define PROFONDEUR_MAX 1000

static Texte *texte_allouer(size_t octets) {
    Texte *t = memoire_objet(O_TEXTE, sizeof(Texte) + octets + 1);
    t->octets = octets;
    t->donnees[octets] = '\0';
    return t;
}

static Valeur texte_vers_valeur(Texte *t) {
    Valeur v;
    v.type = V_TEXTE;
    v.comme.texte = t->donnees;
    return v;
}

Valeur valeur_texte_n(const char *s, size_t octets) {
    Texte *t = texte_allouer(octets);
    memcpy(t->donnees, s, octets);
    t->caracteres = utf8_compter(s, octets);
    return texte_vers_valeur(t);
}

static Texte *g_position_texte = NULL;
static size_t g_position_indice, g_position_octet;

void texte_oublier_position(void) { g_position_texte = NULL; }

size_t texte_decalage(Texte *t, size_t indice) {
    if (t->caracteres == t->octets) return indice < t->octets ? indice : t->octets;
    size_t i = 0, octet = 0;
    if (t == g_position_texte && indice >= g_position_indice) {
        i = g_position_indice;
        octet = g_position_octet;
    }
    octet += utf8_decalage(t->donnees + octet, t->octets - octet, indice - i);
    if (indice <= t->caracteres) {
        g_position_texte = t;
        g_position_indice = indice;
        g_position_octet = octet;
    }
    return octet;
}

Valeur valeur_texte(const char *s) { return valeur_texte_n(s, strlen(s)); }

Valeur valeur_texte_permanent(const char *s, size_t octets) {
    Texte *t = memoire_allouer(sizeof(Texte) + octets + 1);
    memset(t, 0, sizeof(Texte));
    t->objet.type = O_TEXTE;
    t->objet.permanent = 1;
    t->octets = octets;
    memcpy(t->donnees, s, octets);
    t->donnees[octets] = '\0';
    t->caracteres = utf8_compter(s, octets);
    return texte_vers_valeur(t);
}

Valeur valeur_texte_concat(const char *a, size_t la, size_t ca, const char *b, size_t lb, size_t cb) {
    if (la > TEXTE_MAX || lb > TEXTE_MAX - la) erreur_lever(0, "texte trop long");
    Texte *t = texte_allouer(la + lb);
    memcpy(t->donnees, a, la);
    memcpy(t->donnees + la, b, lb);
    /* un caractere peut etre coupe en deux entre a et b */
    int coupe = lb > 0 && ((unsigned char)b[0] & 0xC0) == 0x80;
    t->caracteres = coupe ? utf8_compter(t->donnees, la + lb) : ca + cb;
    return texte_vers_valeur(t);
}

Valeur valeur_liste_vide(void) {
    Liste *l = memoire_objet(O_LISTE, sizeof(Liste));
    l->elements = NULL;
    l->compte = 0;
    l->capacite = 0;
    Valeur v;
    v.type = V_LISTE;
    v.comme.liste = l;
    return v;
}

Valeur valeur_dico_vide(void) {
    Dico *d = memoire_objet(O_DICO, sizeof(Dico));
    memset((char *)d + sizeof(Objet), 0, sizeof(Dico) - sizeof(Objet));
    Valeur v;
    v.type = V_DICO;
    v.comme.dico = d;
    return v;
}

Valeur valeur_module(ModuleVal *m) {
    Valeur v;
    v.type = V_MODULE;
    v.comme.module = m;
    return v;
}

Valeur *membres_chercher(Membres *m, const char *nom) {
    for (int i = 0; i < m->compte; i++) if (m->noms[i] == nom) return &m->valeurs[i];
    return NULL;
}

void membres_definir(Membres *m, const char *nom, Valeur v) {
    Valeur *existant = membres_chercher(m, nom);
    if (existant) { *existant = v; return; }
    if (m->compte >= m->capacite) {
        int capacite = m->capacite ? m->capacite * 2 : 4;
        m->noms = memoire_reallouer(m->noms, sizeof(char *) * (size_t)capacite);
        m->valeurs = memoire_reallouer(m->valeurs, sizeof(Valeur) * (size_t)capacite);
        memoire_compter((long long)(sizeof(char *) + sizeof(Valeur)) * (capacite - m->capacite));
        m->capacite = capacite;
    }
    m->noms[m->compte] = nom;
    m->valeurs[m->compte++] = v;
}

Valeur *classe_methode(Classe *c, const char *nom) {
    for (; c; c = c->parent) {
        Valeur *v = membres_chercher(&c->methodes, nom);
        if (v) return v;
    }
    return NULL;
}

Valeur valeur_classe(const char *nom, Classe *parent) {
    Classe *c = memoire_objet(O_CLASSE, sizeof(Classe));
    c->nom = nom;
    c->parent = parent;
    memset(&c->methodes, 0, sizeof(c->methodes));
    Valeur v;
    v.type = V_CLASSE;
    v.comme.classe = c;
    return v;
}

Valeur valeur_instance(Classe *classe) {
    Instance *o = memoire_objet(O_INSTANCE, sizeof(Instance));
    o->classe = classe;
    memset(&o->champs, 0, sizeof(o->champs));
    Valeur v;
    v.type = V_OBJET;
    v.comme.instance = o;
    return v;
}

const char *valeur_nom_type(Valeur v) {
    switch (v.type) {
        case V_RIEN: return "rien";
        case V_ENTIER: return "entier";
        case V_REEL: return "reel";
        case V_BOOLEEN: return "booleen";
        case V_TEXTE: return "texte";
        case V_LISTE: return "liste";
        case V_DICO: return "dictionnaire";
        case V_FONCTION: return "fonction";
        case V_MODULE: return "module";
        case V_CLASSE: return "classe";
        case V_OBJET: return "objet";
    }
    return "inconnu";
}

int valeur_est_vraie(Valeur v) {
    switch (v.type) {
        case V_RIEN: return 0;
        case V_BOOLEEN: return v.comme.booleen;
        case V_ENTIER: return v.comme.entier != 0;
        case V_REEL: return v.comme.reel != 0.0;
        case V_TEXTE: return v.comme.texte[0] != '\0';
        case V_LISTE: return v.comme.liste->compte > 0;
        case V_DICO: return v.comme.dico->compte > 0;
        case V_FONCTION: case V_MODULE: case V_CLASSE: case V_OBJET: return 1;
    }
    return 0;
}

/* Passer les deux par un double ferait perdre la precision au-dela de 2^53. */
static int comparer_nombres(Valeur a, Valeur b) {
    if (a.type == V_ENTIER && b.type == V_ENTIER) {
        return (a.comme.entier > b.comme.entier) - (a.comme.entier < b.comme.entier);
    }
    double x = valeur_comme_reel(a), y = valeur_comme_reel(b);
    return (x > y) - (x < y);
}

int valeur_comparer(Valeur a, Valeur b) {
    if (a.type == V_TEXTE) return strcmp(a.comme.texte, b.comme.texte);
    return comparer_nombres(a, b);
}

static int egales(Valeur a, Valeur b, int profondeur) {
    if (profondeur > PROFONDEUR_MAX) erreur_lever(0, "comparaison impossible : structure trop imbriquee ou qui se contient elle-meme");
    if (valeur_est_nombre(a) && valeur_est_nombre(b)) {
        if (a.type == V_ENTIER && b.type == V_ENTIER) return a.comme.entier == b.comme.entier;
        return valeur_comme_reel(a) == valeur_comme_reel(b);
    }
    if (a.type != b.type) return 0;
    switch (a.type) {
        case V_RIEN: return 1;
        case V_BOOLEEN: return a.comme.booleen == b.comme.booleen;
        case V_TEXTE: {
            Texte *ta = texte_entete(a.comme.texte), *tb = texte_entete(b.comme.texte);
            return ta->octets == tb->octets && memcmp(ta->donnees, tb->donnees, ta->octets) == 0;
        }
        case V_LISTE: {
            Liste *la = a.comme.liste, *lb = b.comme.liste;
            if (la == lb) return 1;
            if (la->compte != lb->compte) return 0;
            for (int i = 0; i < la->compte; i++) {
                if (!egales(la->elements[i], lb->elements[i], profondeur + 1)) return 0;
            }
            return 1;
        }
        case V_DICO: {
            Dico *da = a.comme.dico, *db = b.comme.dico;
            if (da == db) return 1;
            if (da->compte != db->compte) return 0;
            for (int i = 0; i < da->utilisees; i++) {
                if (!da->entrees[i].presente) continue;
                Valeur *autre = dico_chercher(db, da->entrees[i].cle);
                if (!autre || !egales(da->entrees[i].valeur, *autre, profondeur + 1)) return 0;
            }
            return 1;
        }
        case V_FONCTION: return a.comme.fonction == b.comme.fonction;
        case V_MODULE: return a.comme.module == b.comme.module;
        case V_CLASSE: return a.comme.classe == b.comme.classe;
        case V_OBJET: return a.comme.instance == b.comme.instance;
        default: return 0;
    }
}

int valeur_egales(Valeur a, Valeur b) { return egales(a, b, 0); }

/* --- affichage --- */

typedef struct { char *donnees; size_t taille, capacite; } Tampon;

static void tampon_ajouter(Tampon *t, const char *s, size_t n) {
    if (t->taille + n + 1 > t->capacite) {
        t->capacite = (t->taille + n + 1) * 2;
        t->donnees = memoire_reallouer(t->donnees, t->capacite);
    }
    memcpy(t->donnees + t->taille, s, n);
    t->taille += n;
    t->donnees[t->taille] = '\0';
}

static void tampon_texte(Tampon *t, const char *s) { tampon_ajouter(t, s, strlen(s)); }

static void formater(Tampon *t, Valeur v, int profondeur) {
    char court[64];
    switch (v.type) {
        case V_RIEN: tampon_texte(t, "rien"); return;
        case V_BOOLEEN: tampon_texte(t, v.comme.booleen ? "vrai" : "faux"); return;
        case V_ENTIER:
            snprintf(court, sizeof(court), "%lld", (long long)v.comme.entier);
            tampon_texte(t, court);
            return;
        case V_REEL:
            if (isnan(v.comme.reel)) snprintf(court, sizeof(court), "indefini");
            else if (isinf(v.comme.reel)) snprintf(court, sizeof(court), "%s", v.comme.reel > 0 ? "infini" : "-infini");
            /* 15 chiffres : tout ce qu'un double garantit, sans le bruit binaire
               qui ferait afficher 0.30000000000000004 pour 0.1 + 0.2 */
            else snprintf(court, sizeof(court), "%.15g", v.comme.reel);
            tampon_texte(t, court);
            return;
        case V_TEXTE: tampon_ajouter(t, v.comme.texte, texte_entete(v.comme.texte)->octets); return;
        case V_FONCTION:
            tampon_texte(t, "<fonction "); tampon_texte(t, v.comme.fonction->nom); tampon_texte(t, ">");
            return;
        case V_CLASSE:
            tampon_texte(t, "<classe "); tampon_texte(t, v.comme.classe->nom); tampon_texte(t, ">");
            return;
        case V_OBJET:
            tampon_texte(t, "<objet "); tampon_texte(t, v.comme.instance->classe->nom); tampon_texte(t, ">");
            return;
        case V_MODULE:
            tampon_texte(t, "<module "); tampon_texte(t, v.comme.module->nom); tampon_texte(t, ">");
            return;
        case V_LISTE: {
            Liste *l = v.comme.liste;
            if (l->objet.en_affichage || profondeur > PROFONDEUR_MAX) { tampon_texte(t, "[...]"); return; }
            l->objet.en_affichage = 1;
            tampon_texte(t, "[");
            for (int i = 0; i < l->compte; i++) {
                if (i > 0) tampon_texte(t, " ");
                formater(t, l->elements[i], profondeur + 1);
            }
            tampon_texte(t, "]");
            l->objet.en_affichage = 0;
            return;
        }
        case V_DICO: {
            Dico *d = v.comme.dico;
            if (d->objet.en_affichage || profondeur > PROFONDEUR_MAX) { tampon_texte(t, "{...}"); return; }
            d->objet.en_affichage = 1;
            tampon_texte(t, "{");
            int premier = 1;
            for (int i = 0; i < d->utilisees; i++) {
                if (!d->entrees[i].presente) continue;
                if (!premier) tampon_texte(t, ", ");
                premier = 0;
                formater(t, d->entrees[i].cle, profondeur + 1);
                tampon_texte(t, ": ");
                formater(t, d->entrees[i].valeur, profondeur + 1);
            }
            tampon_texte(t, "}");
            d->objet.en_affichage = 0;
            return;
        }
    }
}

char *valeur_formater(Valeur v) {
    Tampon t = {0};
    tampon_ajouter(&t, "", 0);
    formater(&t, v, 0);
    return t.donnees;
}

/* --- listes --- */

void liste_ajoute(Liste *liste, Valeur v) {
    if (liste->compte >= liste->capacite) {
        if (liste->capacite > (1 << 28)) erreur_lever(0, "liste trop grande");
        int nouvelle = liste->capacite ? liste->capacite * 2 : 4;
        liste->elements = memoire_reallouer(liste->elements, sizeof(Valeur) * (size_t)nouvelle);
        memoire_compter((long long)sizeof(Valeur) * (nouvelle - liste->capacite));
        liste->capacite = nouvelle;
    }
    liste->elements[liste->compte++] = v;
}

/* --- dictionnaires --- */

int dico_cle_valide(Valeur cle) {
    return cle.type == V_TEXTE || cle.type == V_ENTIER || cle.type == V_BOOLEEN;
}

static uint32_t hacher(Valeur cle) {
    if (cle.type == V_TEXTE) {
        uint32_t h = 2166136261u;
        size_t n = texte_entete(cle.comme.texte)->octets;
        for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)cle.comme.texte[i]) * 16777619u;
        return h;
    }
    uint64_t x = cle.type == V_ENTIER ? (uint64_t)cle.comme.entier : (uint64_t)cle.comme.booleen + 0x9e3779b9u;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return (uint32_t)(x ^ (x >> 31));
}

/* Position dans index : celle de la cle, ou la premiere case libre. */
static int position_index(Dico *d, Valeur cle, uint32_t h) {
    uint32_t masque = (uint32_t)d->taille_index - 1;
    uint32_t i = h & masque;
    while (d->index[i] >= 0) {
        EntreeDico *e = &d->entrees[d->index[i]];
        if (e->presente && e->hachage == h && egales(e->cle, cle, 0)) break;
        i = (i + 1) & masque;
    }
    return (int)i;
}

static void dico_reconstruire(Dico *d) {
    int j = 0;
    for (int i = 0; i < d->utilisees; i++) {
        if (d->entrees[i].presente) d->entrees[j++] = d->entrees[i];
    }
    d->utilisees = j;

    if (d->compte > (1 << 27)) erreur_lever(0, "dictionnaire trop grand");
    int capacite = 8;
    while (capacite < d->compte * 2) capacite *= 2;
    long long avant = (long long)d->capacite * (long long)sizeof(EntreeDico) + (long long)d->taille_index * (long long)sizeof(int);
    d->entrees = memoire_reallouer(d->entrees, sizeof(EntreeDico) * (size_t)capacite);
    d->capacite = capacite;
    d->taille_index = capacite * 2;
    d->index = memoire_reallouer(d->index, sizeof(int) * (size_t)d->taille_index);
    memoire_compter((long long)capacite * (long long)sizeof(EntreeDico) + (long long)d->taille_index * (long long)sizeof(int) - avant);
    for (int i = 0; i < d->taille_index; i++) d->index[i] = -1;
    for (int i = 0; i < d->utilisees; i++) {
        d->index[position_index(d, d->entrees[i].cle, d->entrees[i].hachage)] = i;
    }
}

Valeur *dico_chercher(Dico *d, Valeur cle) {
    if (d->compte == 0) return NULL;
    int p = position_index(d, cle, hacher(cle));
    return d->index[p] < 0 ? NULL : &d->entrees[d->index[p]].valeur;
}

void dico_definir(Dico *d, Valeur cle, Valeur v) {
    uint32_t h = hacher(cle);
    if (d->taille_index) {
        int p = position_index(d, cle, h);
        if (d->index[p] >= 0) { d->entrees[d->index[p]].valeur = v; return; }
    }
    if (d->utilisees >= d->capacite) dico_reconstruire(d);
    int p = position_index(d, cle, h);
    EntreeDico *e = &d->entrees[d->utilisees];
    e->cle = cle;
    e->valeur = v;
    e->hachage = h;
    e->presente = 1;
    d->index[p] = d->utilisees++;
    d->compte++;
}

int dico_retirer(Dico *d, Valeur cle, Valeur *retiree) {
    if (d->compte == 0) return 0;
    int p = position_index(d, cle, hacher(cle));
    if (d->index[p] < 0) return 0;
    /* l'index garde sa case : l'entree absente sert de pierre tombale */
    EntreeDico *e = &d->entrees[d->index[p]];
    *retiree = e->valeur;
    e->presente = 0;
    e->cle = valeur_rien();
    e->valeur = valeur_rien();
    d->compte--;
    return 1;
}
