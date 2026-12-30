#ifndef EDITEUR_H
#define EDITEUR_H

#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#include <windows.h>

#include "texte.h"

#define VERSION_EDITEUR "1.2.3"
#define NOM_EDITEUR L"Easy Language"

/* Messages envoyes a la fenetre par les fils d'execution. */
enum {
    WM_SORTIE = WM_APP + 1, /* lParam : wchar_t * a liberer */
    WM_TERMINE,             /* wParam : code de sortie */
    WM_FAUTES,              /* wParam : version verifiee, lParam : wchar_t * a liberer */
    WM_MAJ,                 /* wParam : 1 disponible, 0 a jour, 2 echec ; lParam : numero a liberer */
};

extern HWND g_fenetre;

/* editeur_systeme.c */
void *allouer(size_t n);
void formater(wchar_t *dehors, size_t taille, const wchar_t *format, ...);
void journal_ouvrir(void);
void journaliser(const wchar_t *format, ...);
const wchar_t *journal_chemin(void);

wchar_t *en_large(const char *s, int n);
char *en_utf8(const wchar_t *s, int n);
/* Texte d'un fichier (a liberer), ou NULL. */
wchar_t *fichier_lire(const wchar_t *chemin, int *n);
/* Remplace le fichier sans risquer de le perdre en cas de coupure. */
BOOL fichier_ecrire(const wchar_t *chemin, const wchar_t *s, int n);
FILETIME fichier_date(const wchar_t *chemin);
void chemin_voisin(const wchar_t *nom, wchar_t *dehors);
wchar_t *biblio_lire(const char *module);
void biblio_modules(char *noms, size_t taille);

typedef enum { LANCER, DEBOGUER, CONSTRUIRE } Tache;
BOOL processus_lancer(Tache tache, const wchar_t *fichier, const wchar_t *sortie);
BOOL processus_actif(void);
void processus_fini(void);
void processus_arreter(void);
void processus_repondre(const wchar_t *ligne);

/* Verifie le programme dans un autre processus ; reponse par WM_FAUTES. */
void verifier_programme(const wchar_t *s, int n, unsigned version);
void maj_chercher(void);

int reglage_lire(const wchar_t *nom, int defaut);
void reglage_ecrire(const wchar_t *nom, int valeur);

#define RECENTS_MAX 10
extern wchar_t g_recents[RECENTS_MAX][MAX_PATH];
extern int g_nb_recents;
void recents_charger(void);
void recents_ajouter(const wchar_t *chemin);
void recents_effacer(void);

#endif
