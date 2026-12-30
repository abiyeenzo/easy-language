#ifndef TEXTE_H
#define TEXTE_H

#include <stdint.h>

/* Coeur de l'editeur : document, annulation, frappe assistee, coloration et
   propositions. Aucune dependance a Windows, pour etre teste partout.
   Le texte est en UTF-16, comme wchar_t sous Windows. */

typedef uint16_t u16;
typedef struct { int l, c; } Pos;
typedef struct { u16 *t; int n, cap; } Ligne;

typedef struct {
    Pos debut, fin_avant, fin_apres;
    u16 *avant, *apres;
    int n_avant, n_apres, groupe;
    Pos curseur, ancre; /* avant la modification */
} Modif;

typedef struct {
    Ligne *lignes;
    int nb, cap;
    Pos curseur, ancre; /* selection de l'un a l'autre */
    int colonne;        /* visee en montant et en descendant */
    Modif *modifs;
    int nb_modifs, cap_modifs, ici, sauve;
    int groupe, imbrication, fusion;
    unsigned version;   /* change a chaque modification */
    int crlf;
} Texte;

enum { C_NORMAL, C_MOT_CLE, C_TEXTE, C_NOMBRE, C_COMMENTAIRE, C_FONCTION, C_CONSTANTE, C_MODULE, C_OPERATEUR, C_NB };
enum { D_GAUCHE, D_DROITE, D_HAUT, D_BAS, D_DEBUT, D_FIN };

void texte_charger(Texte *t, const u16 *s, int n);
/* Ajoute a la fin sans annulation possible ; les plus vieilles lignes s'en vont. */
void texte_ajouter(Texte *t, const u16 *s, int n, int lignes_max);
void texte_liberer(Texte *t);
/* A liberer par l'appelant, termine par un zero. */
u16 *texte_extraire(const Texte *t, Pos a, Pos b, int *n);
u16 *texte_tout(const Texte *t, int avec_crlf, int *n);

int pos_comparer(Pos a, Pos b);
int texte_a_selection(const Texte *t);
void texte_bornes(const Texte *t, Pos *a, Pos *b);
Pos texte_borner(const Texte *t, Pos p);
void texte_placer(Texte *t, Pos p, int etendre);
void texte_tout_choisir(Texte *t);
void texte_choisir_mot(Texte *t, Pos p);

/* Toute modification passe par ici : elle est annulable. */
void texte_remplacer(Texte *t, Pos a, Pos b, const u16 *s, int n);
void texte_grouper(Texte *t);
void texte_degrouper(Texte *t);
int texte_annuler(Texte *t);
int texte_retablir(Texte *t);
int texte_modifie(const Texte *t);
void texte_enregistre(Texte *t);

void texte_taper(Texte *t, u16 c);
void texte_coller(Texte *t, const u16 *s, int n);
void texte_entree(Texte *t);
void texte_tabulation(Texte *t, int retirer);
void texte_effacer(Texte *t, int avant, int mot);
void texte_deplacer(Texte *t, int direction, int mot, int etendre, int lignes);
void texte_commenter(Texte *t);
void texte_dupliquer(Texte *t);
void texte_bouger_lignes(Texte *t, int sens);
void texte_supprimer_lignes(Texte *t);

/* Parenthese associee a celle qui touche p ; 0 s'il n'y en a pas. */
int texte_paire(const Texte *t, Pos p, Pos *a, Pos *b);
/* Occurrence suivante (sens 1) ou precedente (-1), en faisant le tour. */
int texte_chercher(const Texte *t, const u16 *motif, int n, Pos depuis, int sens, int casse, Pos *a, Pos *b);
int texte_remplacer_tout(Texte *t, const u16 *motif, int n, const u16 *par, int np, int casse);

/* Une classe C_* par caractere. */
void texte_colorer(const u16 *s, int n, uint8_t *classes);

typedef enum { P_MOT_CLE, P_FONCTION, P_VARIABLE, P_MODULE, P_CLASSE } GenreProposition;
typedef struct {
    char nom[64];
    char detail[160]; /* parametres, puis explication */
    GenreProposition genre;
} Proposition;

/* Source d'un module de la bibliotheque (a liberer), ou NULL. */
typedef char *(*LireModule)(const char *nom, void *donnee);
/* Propositions pour le mot avant le curseur ; *debut : colonne ou il commence.
   Les noms des modules, separes par des espaces, sont dans `modules`. */
int texte_proposer(const Texte *t, const char *modules, LireModule lire, void *donnee, Proposition *p, int max, int *debut);
void texte_accepter(Texte *t, const Proposition *p, int debut);
/* Fonction dont on ecrit les arguments : son nom, sa signature et l'argument en cours. */
int texte_signature(const Texte *t, LireModule lire, void *donnee, Proposition *p, int *argument);

/* Fonctions et classes du document, pour le plan. */
typedef struct { char nom[64]; int ligne, niveau, classe; } Repere;
int texte_plan(const Texte *t, Repere *r, int max);

#endif
