#ifndef VALEUR_H
#define VALEUR_H

#include <stddef.h>
#include <stdint.h>

typedef struct Noeud Noeud;
typedef struct Environnement Environnement;
typedef struct Valeur Valeur;
typedef struct Source Source;

/* A partir de V_TEXTE, la valeur designe un objet du tas. */
typedef enum {
    V_RIEN,
    V_ENTIER,
    V_REEL,
    V_BOOLEEN,
    V_TEXTE,
    V_LISTE,
    V_DICO,
    V_FONCTION,
    V_MODULE,
    V_CLASSE,
    V_OBJET,
} TypeValeur;

typedef enum { O_TEXTE, O_LISTE, O_DICO, O_FONCTION, O_ENVIRONNEMENT, O_CLASSE, O_INSTANCE } TypeObjet;

/* En-tete commun a tout ce que le ramasse-miettes libere (voir memoire.h). */
typedef struct Objet {
    struct Objet *suivant;
    unsigned char type;
    unsigned char marque;
    unsigned char permanent;
    unsigned char seul;         /* texte vise par une seule case : voir texte_joindre */
    unsigned char en_affichage; /* evite de boucler sur une liste qui se contient */
} Objet;

/* v.comme.texte pointe sur donnees : les natifs le lisent comme une chaine
   C ordinaire, et texte_entete() retrouve les longueurs. */
typedef struct {
    Objet objet;
    uint32_t octets;
    uint32_t caracteres; /* points de code ; egal a octets si tout est ASCII */
    uint32_t capacite;   /* octets reserves dans donnees, zero final non compris */
    uint32_t hachage;    /* 0 : pas encore calcule */
    char donnees[];
} Texte;

typedef struct {
    Objet objet;
    Valeur *elements;
    int compte;
    int capacite;
    int perdus; /* cases liberees devant elements par liste_retirer */
} Liste;

typedef struct EntreeDico EntreeDico;

/* Table de hachage qui conserve l'ordre d'insertion. */
typedef struct {
    Objet objet;
    EntreeDico *entrees;
    int utilisees; /* entrees occupees, supprimees comprises */
    int capacite;
    int compte;    /* cles presentes */
    int *index;
    int taille_index;
} Dico;

typedef struct {
    Objet objet;
    const char **parametres;
    int nb_parametres;
    Noeud **bloc;
    int nb_instructions;
    Environnement *env_definition;
    Noeud *noeud;
    const char *nom;
    Source *source;
} FonctionVal;

typedef struct {
    const char *nom;
    Environnement *environnement;
} ModuleVal;

/* Methodes d'une classe ou champs d'un objet. Les noms sont des symboles :
   les comparer revient a comparer des adresses. */
typedef struct {
    const char **noms;
    Valeur *valeurs;
    int compte, capacite;
} Membres;

typedef struct Classe {
    Objet objet;
    const char *nom;
    struct Classe *parent;
    Membres methodes;
} Classe;

typedef struct {
    Objet objet;
    Classe *classe;
    Membres champs;
} Instance;

struct Valeur {
    TypeValeur type;
    union {
        int64_t entier;
        double reel;
        int booleen;
        char *texte;
        Liste *liste;
        Dico *dico;
        FonctionVal *fonction;
        ModuleVal *module;
        Classe *classe;
        Instance *instance;
    } comme;
};

struct EntreeDico {
    Valeur cle;
    Valeur valeur;
    uint32_t hachage;
    int presente;
};

static inline Valeur valeur_rien(void) { Valeur v; v.type = V_RIEN; v.comme.entier = 0; return v; }
static inline Valeur valeur_entier(int64_t n) { Valeur v; v.type = V_ENTIER; v.comme.entier = n; return v; }
static inline Valeur valeur_reel(double n) { Valeur v; v.type = V_REEL; v.comme.reel = n; return v; }
static inline Valeur valeur_booleen(int b) { Valeur v; v.type = V_BOOLEEN; v.comme.entier = 0; v.comme.booleen = b ? 1 : 0; return v; }
static inline int valeur_est_nombre(Valeur v) { return v.type == V_ENTIER || v.type == V_REEL; }
static inline double valeur_comme_reel(Valeur v) { return v.type == V_ENTIER ? (double)v.comme.entier : v.comme.reel; }
static inline Texte *texte_entete(const char *donnees) { return (Texte *)(donnees - offsetof(Texte, donnees)); }

Valeur *membres_chercher(Membres *m, const char *nom);
void membres_definir(Membres *m, const char *nom, Valeur v);
/* Methode de la classe ou d'un de ses parents, ou NULL. */
Valeur *classe_methode(Classe *c, const char *nom);
Valeur valeur_classe(const char *nom, Classe *parent);
Valeur valeur_instance(Classe *classe);

Valeur valeur_texte(const char *s);
/* Position en octets d'un caractere. Reprend de la derniere demandee : un
   parcours lettre par lettre ne relit pas le texte depuis le debut. */
size_t texte_decalage(Texte *t, size_t indice);
void texte_oublier_position(void);
Valeur valeur_texte_n(const char *s, size_t octets);
/* Meme chose si l'appelant sait que tout est ASCII. */
Valeur valeur_texte_ascii(const char *s, size_t octets);
static inline int texte_est_ascii(const char *s) { return texte_entete(s)->octets == texte_entete(s)->caracteres; }
/* Texte jamais libere : constantes de l'arbre syntaxique. */
Valeur valeur_texte_permanent(const char *s, size_t octets);
#define TEXTE_MAX ((size_t)1 << 30)
/* ca et cb : nombre de caracteres de a et de b */
Valeur valeur_texte_concat(const char *a, size_t la, size_t ca, const char *b, size_t lb, size_t cb);
/* Ajoute d a la fin du texte g. Si g n'est vise que par une case, que le
   resultat va remplacer, il est agrandi sur place ; sinon il est recopie. */
Valeur texte_joindre(Valeur g, Valeur d);
/* Texte vide pret a grandir. */
Valeur valeur_texte_tampon(void);
/* A appeler quand une valeur est rangee a un deuxieme endroit. */
static inline void texte_partager(Valeur v) { if (v.type == V_TEXTE) texte_entete(v.comme.texte)->objet.seul = 0; }
static inline int textes_egaux(const char *a, const char *b) {
    Texte *x = texte_entete(a), *y = texte_entete(b);
    return a == b || (x->octets == y->octets && __builtin_memcmp(a, b, x->octets) == 0);
}
/* Ecrit n en decimal, sans zero final ; renvoie la longueur. */
int entier_ecrire(int64_t n, char dehors[24]);
Valeur valeur_liste_vide(void);
Valeur valeur_dico_vide(void);
Valeur valeur_module(ModuleVal *m);

int valeur_est_vraie(Valeur v);
int valeur_egales(Valeur a, Valeur b);
/* Compare deux nombres ou deux textes : <0, 0 ou >0. NaN n'est pas gere ici. */
int valeur_comparer(Valeur a, Valeur b);
const char *valeur_nom_type(Valeur v);

/* Chaine allouee, a liberer avec free(). */
char *valeur_formater(Valeur v);

void liste_ajoute(Liste *liste, Valeur v);
/* Place pour nb elements de plus. */
void liste_reserver(Liste *liste, int nb);
Valeur liste_retirer(Liste *liste, int indice);

int dico_cle_valide(Valeur cle);
Valeur *dico_chercher(Dico *d, Valeur cle);
void dico_definir(Dico *d, Valeur cle, Valeur v);
int dico_retirer(Dico *d, Valeur cle, Valeur *retiree);

#endif
