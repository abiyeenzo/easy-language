#include "valeur.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "erreur.h"
#include "memoire.h"
#include "utf8.h"

#define PROFONDEUR_MAX 1000

static Texte *texte_reserver(size_t octets, size_t capacite) {
    if (capacite > TEXTE_MAX) capacite = TEXTE_MAX;
    if (octets > capacite) erreur_lever(0, "texte trop long");
    Texte *t = memoire_objet(O_TEXTE, sizeof(Texte) + capacite + 1);
    t->octets = (uint32_t)octets;
    t->capacite = (uint32_t)capacite;
    t->hachage = 0;
    t->donnees[octets] = '\0';
    return t;
}

static Valeur texte_vers_valeur(Texte *t) {
    Valeur v;
    v.type = V_TEXTE;
    v.comme.texte = t->donnees;
    return v;
}

static Texte *texte_allouer(size_t octets) { return texte_reserver(octets, octets); }

/* Texte vide et caracteres ASCII : un seul exemplaire de chacun. */
static Valeur texte_court(int c) {
    static Valeur courts[129];
    if (courts[c + 1].type != V_TEXTE) {
        char s = (char)c;
        courts[c + 1] = valeur_texte_permanent(&s, c < 0 ? 0 : 1);
    }
    return courts[c + 1];
}

Valeur valeur_texte_ascii(const char *s, size_t octets) {
    if (octets == 0) return texte_court(-1);
    if (octets == 1 && (unsigned char)s[0] < 0x80) return texte_court(s[0]); /* un octet invalide compte aussi pour un caractere */
    Texte *t = texte_allouer(octets);
    memcpy(t->donnees, s, octets);
    t->caracteres = (uint32_t)octets;
    return texte_vers_valeur(t);
}

Valeur valeur_texte_n(const char *s, size_t octets) {
    if (octets == 0) return texte_court(-1);
    if (octets == 1 && (unsigned char)s[0] < 0x80) return texte_court(s[0]);
    Texte *t = texte_allouer(octets);
    memcpy(t->donnees, s, octets);
    t->caracteres = (uint32_t)utf8_compter(s, octets);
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
    t->octets = t->capacite = (uint32_t)octets;
    memcpy(t->donnees, s, octets);
    t->donnees[octets] = '\0';
    t->caracteres = (uint32_t)utf8_compter(s, octets);
    return texte_vers_valeur(t);
}

Valeur valeur_texte_concat(const char *a, size_t la, size_t ca, const char *b, size_t lb, size_t cb) {
    if (la > TEXTE_MAX || lb > TEXTE_MAX - la) erreur_lever(0, "texte trop long");
    Texte *t = texte_allouer(la + lb);
    memcpy(t->donnees, a, la);
    memcpy(t->donnees + la, b, lb);
    /* un caractere peut etre coupe en deux entre a et b */
    int coupe = lb > 0 && ((unsigned char)b[0] & 0xC0) == 0x80;
    t->caracteres = (uint32_t)(coupe ? utf8_compter(t->donnees, la + lb) : ca + cb);
    return texte_vers_valeur(t);
}

Valeur valeur_texte_tampon(void) {
    Texte *t = texte_reserver(0, 40);
    t->caracteres = 0;
    t->objet.seul = 1;
    return texte_vers_valeur(t);
}

int entier_ecrire(int64_t n, char dehors[24]) {
    char chiffres[24];
    int k = 0, i = 0;
    uint64_t x = n < 0 ? 0 - (uint64_t)n : (uint64_t)n;
    do { chiffres[k++] = (char)('0' + x % 10); x /= 10; } while (x);
    if (n < 0) dehors[i++] = '-';
    while (k) dehors[i++] = chiffres[--k];
    return i;
}

Valeur texte_joindre(Valeur g, Valeur d) {
    char court[24], *libre = NULL;
    const char *b;
    size_t lb, cb;
    if (d.type == V_TEXTE) {
        b = d.comme.texte;
        lb = texte_entete(b)->octets;
        cb = texte_entete(b)->caracteres;
    } else if (d.type == V_ENTIER) {
        b = court;
        lb = cb = (size_t)entier_ecrire(d.comme.entier, court);
    } else {
        b = libre = valeur_formater(d);
        lb = strlen(b);
        cb = utf8_compter(b, lb);
    }
    Texte *t = texte_entete(g.comme.texte);
    size_t la = t->octets, ca = t->caracteres;
    if (!t->objet.seul || t->capacite - la < lb) {
        Texte *neuf = texte_reserver(la + lb, t->objet.seul ? (la + lb) * 2 : la + lb + 16);
        memcpy(neuf->donnees, t->donnees, la);
        neuf->objet.seul = 1;
        t = neuf;
    }
    memcpy(t->donnees + la, b, lb);
    t->donnees[la + lb] = '\0';
    t->octets = (uint32_t)(la + lb);
    t->hachage = 0;
    int coupe = lb > 0 && ((unsigned char)b[0] & 0xC0) == 0x80;
    if (coupe) texte_oublier_position();
    t->caracteres = (uint32_t)(coupe ? utf8_compter(t->donnees, la + lb) : ca + cb);
    free(libre);
    return texte_vers_valeur(t);
}

Valeur valeur_liste_vide(void) {
    Liste *l = memoire_objet(O_LISTE, sizeof(Liste));
    l->elements = NULL;
    l->compte = 0;
    l->capacite = 0;
    l->perdus = 0;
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
        m->noms = memoire_agrandir(m->noms, sizeof(char *) * (size_t)m->capacite, sizeof(char *) * (size_t)capacite);
        m->valeurs = memoire_agrandir(m->valeurs, sizeof(Valeur) * (size_t)m->capacite, sizeof(Valeur) * (size_t)capacite);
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
        case V_TEXTE: return textes_egaux(a.comme.texte, b.comme.texte);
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

typedef struct { char *donnees; size_t taille, capacite, max; int plein; } Tampon;

static void tampon_ajouter(Tampon *t, const char *s, size_t n) {
    if (t->plein || n > t->max - t->taille) { t->plein = 1; return; }
    if (t->taille + n + 1 > t->capacite) {
        t->capacite = (t->taille + n + 1) * 2;
        if (t->capacite > t->max + 1) t->capacite = t->max + 1;
        t->donnees = memoire_reallouer(t->donnees, t->capacite);
    }
    memcpy(t->donnees + t->taille, s, n);
    t->taille += n;
    t->donnees[t->taille] = '\0';
}

static void tampon_texte(Tampon *t, const char *s) { tampon_ajouter(t, s, strlen(s)); }

/* Ecrit comme %.15g un nombre d'au plus 4 decimales. Un produit entier par
   10000, sous 10^15, garantit que ces decimales sont les bonnes. */
static int reel_simple(double x, char *dehors) {
    double y = x * 10000.0;
    if (!(y > -1e15 && y < 1e15) || y != (double)(int64_t)y || (x == 0.0 && signbit(x))) return 0;
    int64_t m = (int64_t)y;
    if (m < 0) { *dehors++ = '-'; m = -m; }
    int n = entier_ecrire(m / 10000, dehors), reste = (int)(m % 10000);
    if (reste) {
        dehors[n++] = '.';
        for (int d = 1000; reste; reste %= d, d /= 10) dehors[n++] = (char)('0' + reste / d);
    }
    dehors[n] = '\0';
    return 1;
}

static void formater(Tampon *t, Valeur v, int profondeur) {
    char court[64];
    switch (v.type) {
        case V_RIEN: tampon_texte(t, "rien"); return;
        case V_BOOLEEN: tampon_texte(t, v.comme.booleen ? "vrai" : "faux"); return;
        case V_ENTIER:
            tampon_ajouter(t, court, (size_t)entier_ecrire(v.comme.entier, court));
            return;
        case V_REEL:
            if (reel_simple(v.comme.reel, court)) { tampon_texte(t, court); return; }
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
            for (int i = 0; i < l->compte && !t->plein; i++) {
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
            for (int i = 0; i < d->utilisees && !t->plein; i++) {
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
    Tampon t = {.max = memoire_tampon_max()};
    tampon_ajouter(&t, "", 0);
    formater(&t, v, 0);
    if (t.plein) { free(t.donnees); erreur_lever(0, "texte trop long"); }
    return t.donnees;
}

/* --- listes --- */

void liste_reserver(Liste *liste, int nb) {
    if (nb <= liste->capacite - liste->compte) return;
    if (liste->perdus) { /* reprend d'abord la place laissee devant */
        int perdus = liste->perdus, assez = perdus >= liste->compte / 2;
        memmove(liste->elements - perdus, liste->elements, sizeof(Valeur) * (size_t)liste->compte);
        liste->elements -= perdus;
        liste->capacite += perdus;
        liste->perdus = 0;
        if (assez && nb <= liste->capacite - liste->compte) return;
    }
    if (nb > (1 << 29) - liste->compte) erreur_lever(0, "liste trop grande");
    int nouvelle = liste->capacite ? liste->capacite * 2 : 4;
    if (nouvelle < liste->compte + nb) nouvelle = liste->compte + nb;
    liste->elements = memoire_agrandir(liste->elements, sizeof(Valeur) * (size_t)liste->capacite, sizeof(Valeur) * (size_t)nouvelle);
    memoire_compter((long long)sizeof(Valeur) * (nouvelle - liste->capacite));
    liste->capacite = nouvelle;
}

Valeur liste_retirer(Liste *l, int i) {
    Valeur retiree = l->elements[i];
    if (i < l->compte / 2) {
        memmove(l->elements + 1, l->elements, sizeof(Valeur) * (size_t)i);
        l->elements++;
        l->perdus++;
        l->capacite--;
    } else {
        memmove(l->elements + i, l->elements + i + 1, sizeof(Valeur) * (size_t)(l->compte - i - 1));
    }
    l->compte--;
    return retiree;
}

void liste_ajoute(Liste *liste, Valeur v) {
    if (liste->compte >= liste->capacite) liste_reserver(liste, 1);
    liste->elements[liste->compte++] = v;
}

/* --- dictionnaires --- */

int dico_cle_valide(Valeur cle) {
    return cle.type == V_TEXTE || cle.type == V_ENTIER || cle.type == V_BOOLEEN;
}

/* Change a chaque lancement : des cles choisies pour se telescoper ne le
   restent pas. L'ordre d'un dictionnaire n'en depend pas. */
static uint64_t graine(void) {
    static uint64_t g = 0;
    if (!g) g = ((uint64_t)time(NULL) * 0x9e3779b97f4a7c15ull ^ (uint64_t)(uintptr_t)&g ^ ((uint64_t)clock() << 40)) | 1;
    return g;
}

static uint32_t hacher_texte(Texte *t) {
    if (t->hachage) return t->hachage;
    const char *s = t->donnees;
    size_t n = t->octets;
    uint64_t h = graine() ^ n, x;
    for (; n >= 8; s += 8, n -= 8) {
        memcpy(&x, s, 8);
        h = (h ^ x) * 0xbf58476d1ce4e5b9ull;
        h ^= h >> 32;
    }
    x = 0;
    memcpy(&x, s, n);
    h = (h ^ x) * 0x94d049bb133111ebull;
    h ^= h >> 32;
    t->hachage = (uint32_t)h ? (uint32_t)h : 1;
    return t->hachage;
}

/* Des entiers qui se suivent restent voisins dans la table. */
static inline uint32_t hacher(Valeur cle) {
    if (cle.type == V_TEXTE) return hacher_texte(texte_entete(cle.comme.texte));
    uint64_t x = cle.type == V_ENTIER ? (uint64_t)cle.comme.entier : (uint64_t)cle.comme.booleen;
    return (uint32_t)x + (uint32_t)(x >> 32) * 0x9e3779b1u;
}

static inline int cles_egales(Valeur a, Valeur b) {
    if (a.type != b.type) return 0;
    if (a.type == V_TEXTE) return textes_egaux(a.comme.texte, b.comme.texte);
    return a.type == V_ENTIER ? a.comme.entier == b.comme.entier : a.comme.booleen == b.comme.booleen;
}

/* Position dans index : celle de la cle, ou la premiere case libre. */
static inline int position_index(Dico *d, Valeur cle, uint32_t h) {
    uint32_t masque = (uint32_t)d->taille_index - 1, i = h & masque, reste = h;
    while (d->index[i] >= 0) {
        EntreeDico *e = &d->entrees[d->index[i]];
        if (e->hachage == h && e->presente && cles_egales(e->cle, cle)) break;
        reste >>= 5; /* fait intervenir tous les bits, puis visite chaque case */
        i = (i * 5 + reste + 1) & masque;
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
    d->entrees = memoire_agrandir(d->entrees, sizeof(EntreeDico) * (size_t)d->capacite, sizeof(EntreeDico) * (size_t)capacite);
    d->capacite = capacite;
    memoire_rendre(d->index, sizeof(int) * (size_t)d->taille_index);
    d->taille_index = capacite * 2;
    d->index = memoire_bloc(sizeof(int) * (size_t)d->taille_index);
    memoire_compter((long long)capacite * (long long)sizeof(EntreeDico) + (long long)d->taille_index * (long long)sizeof(int) - avant);
    memset(d->index, 0xFF, sizeof(int) * (size_t)d->taille_index);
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
