#ifndef INTERPRETEUR_H
#define INTERPRETEUR_H

#include "noeuds.h"
#include "environnement.h"

typedef void (*HookInstruction)(Noeud *instruction, Environnement *env);

/* Appele juste avant chaque instruction executee si defini (NULL par
   defaut). Utilise par le debogueur pour le pas-a-pas et les points
   d'arret, sans toucher au chemin normal d'execution. */
void interpreteur_definir_hook(HookInstruction hook);

/* Repertoire de base utilise pour resoudre les chemins relatifs d'un
   'importe'. A definir avant d'appeler interpreteur_executer (main.c /
   debogueur_main.c le derivent du fichier passe en argument). */
void interpreteur_definir_dossier(const char *dossier);

/* A appeler une fois, avant toute analyse. Renvoie la portee globale. */
Environnement *interpreteur_initialiser(void);

/* Ce que renvoie arguments() dans le script. */
void interpreteur_definir_arguments(int nb, char **arguments);

/* Mode protege : ni fichiers, ni reseau, ni reglages de l'ordinateur, et une
   memoire limitee. Ne peut plus etre quitte. */
void interpreteur_proteger(void);

/* Fichier correspondant a un 'importe' ecrit dans un script de 'dossier'. */
void interpreteur_chemin_module(char *dehors, size_t taille, const char *dossier, const char *nom, int systeme, int ligne);

void interpreteur_executer(Noeud *programme, Environnement *globales);

/* Execute une saisie de la console et affiche la valeur des expressions.
   Une erreur est affichee sans quitter ; renvoie 0 dans ce cas. 'texte'
   doit rester valide : les fonctions definies y font reference. */
int interpreteur_executer_interactif(const char *texte, Environnement *globales);

/* Voir erreur_lever : ne revient jamais. */
_Noreturn void interpreteur_erreur(int ligne, const char *msg);

/* Conversion verifiee : erreur si la valeur ne tient pas sur 64 bits. */
int64_t interpreteur_reel_vers_entier(double d, int ligne);

/* Appelle une Valeur de type V_FONCTION avec les arguments donnes, comme
   le ferait un appel normal dans le script. Exposee pour les natifs qui
   ont besoin de rappeler dans le script (callbacks) : voir natifs_gui.c,
   ou une fonction Easy Language peut etre enregistree comme gestionnaire
   du clic sur un bouton. Erreur d'execution si 'fonction' n'est pas une
   V_FONCTION. */
Valeur interpreteur_appeler(Valeur fonction, Valeur *args, int nb_args, int ligne);

/* Ce qu'une fonction native permet et que le mode protege interdit. */
#define ACCES_FICHIERS 1
#define ACCES_INTERNET 2
int interpreteur_acces(const char *nom);

/* strcmp seulement si la premiere lettre convient : les natifs se cherchent en
   file. */
#define NOM_EST(nom, attendu) ((nom)[0] == (attendu)[0] && strcmp(nom, attendu) == 0)

#endif
