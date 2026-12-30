#ifndef NOEUDS_H
#define NOEUDS_H

#include "valeur.h"

typedef enum {
    N_PROGRAMME, N_DECLARATION, N_AFFECTATION, N_AFFICHE, N_DEMANDE,
    N_SI, N_TANTQUE, N_POUR, N_POUR_CHAQUE, N_FONCTION_DEF, N_RETOURNE,
    N_ARRETE, N_CONTINUE, N_EXPR_INSTRUCTION, N_AFFECTATION_INDEX,
    N_LITTERAL_ENTIER, N_LITTERAL_REEL, N_LITTERAL_TEXTE, N_LITTERAL_BOOLEEN, N_LITTERAL_RIEN,
    N_VARIABLE, N_BINAIRE, N_UNAIRE, N_APPEL, N_LISTE, N_INDEXATION,
    N_IMPORTATION, N_ACCES_MEMBRE, N_APPEL_METHODE,
    N_DICO, N_TEXTE_F, N_ESSAIE, N_CLASSE, N_AFFECTATION_MEMBRE,
} TypeNoeud;

typedef enum {
    OP_PLUS, OP_MOINS, OP_FOIS, OP_DIVISE, OP_MODULO,
    OP_EGAL, OP_DIFFERENT, OP_INF, OP_SUP, OP_INF_EGAL, OP_SUP_EGAL,
    OP_ET, OP_OU, OP_NON, OP_NEG,
} Operateur;

typedef struct {
    Noeud *condition;
    Noeud **bloc;
    int nb_bloc;
} Branche;

struct Noeud {
    TypeNoeud type;
    int ligne;

    /* litteraux */
    long long entier;
    double reel;
    Valeur constante;   /* texte litteral, invite de demande */
    const char *texte;  /* chemin d'une importation */
    int booleen;

    /* variable / declaration / affectation / demande / appel / fonction_def / pour / pour_chaque
       importation (nom = alias, peut etre NULL ; texte = chemin) / acces_membre / appel_methode (nom = membre) */
    const char *nom;

    /* expressions generiques */
    Noeud *gauche;
    Noeud *droite;
    Noeud *cible;
    Noeud *index;
    Noeud *expression;
    Operateur operateur;
    int composee; /* affectation_index : "l[i] += x", operateur dit lequel */

    /* listes d'enfants (affiche, appel, liste litterale, arguments, morceaux
       d'un f"...", cles et valeurs alternees d'un dictionnaire) */
    Noeud **enfants;
    int nb_enfants;

    /* si ; essaie range son bloc dans bloc et celui d'attrape dans sinon */
    Branche *branches;
    int nb_branches;
    Noeud **sinon;
    int nb_sinon;

    /* tantque / pour / pour_chaque / fonction_def */
    Noeud **bloc;
    int nb_bloc;

    /* pour */
    Noeud *depart;
    Noeud *fin;
    Noeud *pas;

    /* fonction_def */
    const char **parametres;
    int nb_parametres;

    /* programme */
    Noeud **instructions;
    int nb_instructions;

    /* appel ecrit natif.nom(...) : ignore toute fonction du meme nom */
    int natif_force;

    /* variable / affectation / appel (cible) : position mise en cache
       (niveau = nombre de portees parentes a remonter, indice = position
       dans cette portee) pour eviter de reparcourir toute la chaine de
       portees a chaque evaluation. -1 = pas encore resolu. Voir
       environnement_chercher_cache. */
    int cache_niveau;
    int cache_indice;

    /* fonction_def et boucles : code compile (voir machine.c), NULL si le
       bloc n'est pas compilable ; code_essaye evite de recommencer. */
    struct Code *code;
    int code_essaye;
    Noeud *enveloppe; /* fonction_def : natif a appeler directement, ou NULL */

    /* importation : 1 si "importe nom" (sans chemin, bibliotheque standard
       fournie avec l'executable), 0 si "importe "chemin.elg"" (fichier de
       l'utilisateur, resolu relativement au script). */
    int importation_systeme;
};

#endif
