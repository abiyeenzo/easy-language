#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdio.h>

/* Sous Windows : arguments en UTF-8 et console en UTF-8. Sans effet ailleurs. */
void util_preparer_console(int *argc, char ***argv);

/* fopen avec un chemin en UTF-8 sur toutes les plateformes. */
FILE *ouvrir_fichier(const char *chemin, const char *mode);

/* Contenu entier du fichier, suivi d'un zero. NULL (et errno) en cas
   d'echec ; un dossier donne EISDIR. 'taille' peut etre NULL. */
char *lire_fichier_complet(const char *chemin, size_t *taille);

/* Script a executer : affiche l'erreur et quitte s'il est illisible. */
char *lire_fichier(const char *chemin);

/* Ligne lue au clavier, sans le retour a la ligne, ou NULL en fin d'entree. */
char *lire_ligne_entree(void);

#ifdef _WIN32
#include <wchar.h>
wchar_t *utf8_vers_large(const char *s);
char *large_vers_utf8(const wchar_t *s);
#endif

/* Ecrit dans 'dehors' le dossier contenant 'chemin' (sans le separateur
   final), ou "." si 'chemin' ne contient aucun separateur. */
void obtenir_dossier(char *dehors, size_t taille, const char *chemin);

/* Ecrit dans 'dehors' le dossier contenant l'executable en cours (sans le
   separateur final), ou "." si indeterminable. Sert a localiser la
   bibliotheque standard fournie a cote de l'executable (dossier
   bibliotheque/), independamment du dossier du script en cours
   d'execution : voir "importe nom" (sans chemin) dans interpreteur.c. */
void obtenir_dossier_executable(char *dehors, size_t taille);

/* Chemin complet de l'executable en cours ; 0 s'il est inconnu. */
int obtenir_executable(char *dehors, size_t taille);

/* Renvoient 1 si l'operation a reussi. deplacer_fichier remplace la destination. */
int supprimer_fichier(const char *chemin);
int deplacer_fichier(const char *source, const char *destination);

/* Decoupe une source en lignes (sans '\n' ni '\r' final). *nb_dehors recoit
   le nombre de lignes. Le tableau et ses chaines ne sont jamais liberes. */
char **decouper_lignes(const char *source, int *nb_dehors);

#endif
