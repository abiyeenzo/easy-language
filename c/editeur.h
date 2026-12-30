#ifndef EDITEUR_H
#define EDITEUR_H

#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#include <windows.h>

#include "texte.h"

#ifndef VERSION_EDITEUR
#define VERSION_EDITEUR "1.2.7"
#endif
#define LARGE_(s) L##s
#define LARGE(s) LARGE_(s)
#define VERSION_LARGE LARGE(VERSION_EDITEUR)
#define NOM_EDITEUR L"Easy Language"

/* Messages envoyes a la fenetre par les fils d'execution. */
enum {
    WM_SORTIE = WM_APP + 1, /* lParam : wchar_t * a liberer */
    WM_TERMINE,             /* wParam : code de sortie */
    WM_FAUTES,              /* wParam : version verifiee, lParam : wchar_t * a liberer */
    WM_MAJ,                 /* wParam : 1 disponible, 0 a jour, 2 echec, 3 prete a installer ; lParam : numero a liberer */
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
/* suite : le .exe a creer, ou les lignes d'arret du debogueur (" 3 8"). */
BOOL processus_lancer(Tache tache, const wchar_t *fichier, const wchar_t *suite);
extern volatile LONG g_sorties_en_attente; /* a decrementer a chaque WM_SORTIE */
BOOL processus_actif(void);
void processus_fini(void);
void processus_arreter(void);
void processus_repondre(const wchar_t *ligne);

/* Verifie le programme dans un autre processus ; reponse par WM_FAUTES. */
void verifier_programme(const wchar_t *s, int n, unsigned version);
BOOL du_store(void);
void maj_chercher(BOOL demandee);
void maj_installer(BOOL relancer, const wchar_t *fichier);

int reglage_lire(const wchar_t *nom, int defaut);
void reglage_ecrire(const wchar_t *nom, int valeur);

#define RECENTS_MAX 10
extern wchar_t g_recents[RECENTS_MAX][MAX_PATH];
extern int g_nb_recents;
void recents_charger(void);
void recents_ajouter(const wchar_t *chemin);
void recents_effacer(void);

/* editeur_dessin.c : tout est dessine dans une image, copiee d'un coup. */
typedef uint32_t Couleur; /* 0xRRVVBB */
enum {
    T_FOND, T_BARRE, T_PANNEAU, T_LIGNE, T_SELECTION, T_SURVOL, T_TRAIT, T_CARTE,
    T_TEXTE, T_DISCRET, T_ACCENT, T_SUR_ACCENT, T_VIOLET, T_ERREUR, T_REUSSITE, T_TROUVE, T_PAUSE,
    T_SYNTAXE, T_NB = T_SYNTAXE + C_NB
};
enum { P_CODE, P_CODE_GRAS, P_UI, P_UI_GRAS, P_PETIT, P_TITRE, P_ICONE, P_ICONE_PETITE, P_NB };
enum { A_GAUCHE, A_CENTRE, A_DROITE };

extern const Couleur *g_theme;
extern int g_dpi, g_car, g_ligne, g_monte; /* cellule du code ; monte : du haut de la ligne au texte */
int dp(int x);
RECT rc(int x, int y, int l, int h);

void dessin_theme(BOOL sombre);
void dessin_polices(int zoom);
HDC dessin_image(HDC modele, int l, int h);
void dessin_couper(const RECT *r); /* NULL : toute l'image */
void remplir(RECT r, Couleur c);
void voiler(RECT r, Couleur c, int alpha);
void arrondi(RECT r, int rayon, Couleur c);
void cadre(RECT r, int rayon, Couleur trait, Couleur fond);
void ombre(RECT r);
void vague(int x, int y, int l, Couleur c);
int largeur(int police, const wchar_t *s, int n);
int hauteur(int police);
void ecrire(int police, int x, int y, const wchar_t *s, int n, Couleur c);
void ecrire_dans(int police, RECT r, const wchar_t *s, Couleur c, int alignement);
int paragraphe(int police, RECT r, const wchar_t *s, Couleur c, BOOL mesurer);
void ecrire_code(int x, int y, const u16 *s, int n, Couleur c, BOOL gras);

#endif
