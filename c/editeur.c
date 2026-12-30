/* Editeur Easy Language : la fenetre, ses commandes et son affichage.
   Tout est redessine a chaque changement ; le dessin note au passage les zones
   cliquables, relues par la souris. */
#include "editeur.h"
#include "ressources.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <windowsx.h>
#include <wchar.h>
#include <wctype.h>

#define CLASSE L"EasyLanguageEditeur"
#define GUIDE L"https://abiyeenzo.github.io/easy-language/documentation.html"
#define VERSIONS L"https://github.com/abiyeenzo/easy-language/releases/latest"
#define DOCS_MAX 64
#define POINTS_MAX 60
#define SORTIE_MAX 20000

/* ------------------------------------------------------------------ */
/* etat                                                               */

typedef struct { int ligne; wchar_t *message, *correction; } Faute;

typedef struct {
    Texte t;
    wchar_t chemin[MAX_PATH]; /* vide : jamais enregistre */
    wchar_t nom[MAX_PATH];
    FILETIME date;
    int x, y; /* defilement, en pixels */
    Faute *fautes;
    int nb_fautes;
    int points[POINTS_MAX], nb_points; /* lignes d'arret, a partir de 0 */
} Doc;

typedef struct { wchar_t t[512]; int n, curseur, ancre, x; } Champ;
typedef struct { wchar_t chemin[MAX_PATH]; short niveau; BYTE dossier, ouvert; } Entree;
typedef enum { F_CODE, F_SORTIE, F_SAISIE, F_RECHERCHE, F_REMPLACE, F_PALETTE } Foyer;
enum { O_RESULTAT, O_PROBLEMES, O_VARIABLES };
/* debogueur : ce qu'on attend de lui */
enum { D_ETEINT, D_COURT, D_INVITE, D_VARIABLES, D_PAUSE, D_REGLE };

static Doc *g_docs[DOCS_MAX];
static int g_nb_docs, g_actif_doc;
static Foyer g_foyer;
static BOOL g_sombre, g_cote, g_panneau;
static int g_zoom, g_l_cote, g_h_panneau, g_onglet_panneau;
static struct { RECT tout, barre, cote, onglets, code, panneau, contenu, etat; } g_r;

static Texte g_sortie, g_variables;
static int g_sortie_y, g_cote_y, g_problemes_y, g_variables_y;
static BOOL g_sortie_suit = TRUE;
static wchar_t g_etat_execution[160];
static ULONGLONG g_depart;
static Tache g_tache;
static BOOL g_arret_demande;
static wchar_t g_exe[MAX_PATH];
static Champ g_saisie;

static int g_dbg, g_dbg_ligne = -1, g_dbg_attend, g_dbg_envoyes[POINTS_MAX], g_dbg_nb_envoyes;
static Doc *g_dbg_doc;
static wchar_t *g_flux;
static size_t g_flux_n;

static Champ g_cherche, g_remplace;
static BOOL g_recherche, g_avec_remplace, g_casse;

static Champ g_palette;
static BOOL g_palette_ouverte;
static int g_palette_choix, g_palette_y;
typedef struct { wchar_t nom[MAX_PATH], detail[MAX_PATH]; int genre, valeur, note; } Choix;
enum { G_COMMANDE, G_FICHIER, G_LIGNE, G_REPERE, G_EXEMPLE };
#define CHOIX_MAX 600
static Choix g_choix[CHOIX_MAX];
static int g_nb_choix;

#define PROPOSITIONS_MAX 300
static Proposition g_props[PROPOSITIONS_MAX], g_signature;
static int g_nb_props, g_prop, g_prop_haut, g_prop_debut, g_argument;
static BOOL g_prop_choisie, g_a_signature;
static char g_modules[4096];

#define ENTREES_MAX 3000
static Entree g_arbre[ENTREES_MAX];
static int g_nb_arbre;
static wchar_t g_dossier[MAX_PATH], g_ouverts[64][MAX_PATH];
static int g_nb_ouverts;

static unsigned g_verif;
static Doc *g_verif_doc;
static BOOL g_verif_en_cours;

static int g_faute_vue = -1;
static RECT g_faute_cadre;
static BOOL g_maj_auto, g_relancer, g_a_installer;
static wchar_t g_avis[256], g_avis_bouton[40];
static int g_avis_commande;
static POINT g_caret;
static int g_caret_h;

enum { M_VERIFIER = 1, M_AVIS, M_BULLE, M_TIRER, M_DUREE };

/* zones cliquables */
typedef struct { RECT r; int commande, valeur; const wchar_t *bulle; } Zone;
static Zone g_zones[1024];
static int g_nb_zones;
static int g_chaude_c, g_chaude_v; /* zone sous la souris */
static POINT g_souris;
static BOOL g_bulle;
typedef struct { int *y; int total, vue; RECT piste; BOOL plat; } Defil;
static Defil g_defils[12];
static int g_nb_defils;
enum { T_RIEN, T_CODE, T_SORTIE, T_DEFIL, T_COTE, T_PANNEAU_H, T_CHAMP };
static struct { int quoi, indice, depart, origine; } g_tire;

/* ------------------------------------------------------------------ */
/* commandes                                                          */

enum {
    K_RIEN, K_NOUVEAU, K_OUVRIR, K_DOSSIER, K_ENREGISTRER, K_ENREGISTRER_SOUS, K_FERMER, K_QUITTER, K_RECENTS,
    K_ANNULER, K_RETABLIR, K_COUPER, K_COPIER, K_COLLER, K_TOUT, K_CHERCHER, K_REMPLACER, K_SUIVANT, K_PRECEDENT,
    K_COMMENTER, K_DUPLIQUER, K_MONTER, K_DESCENDRE, K_SUPPRIMER, K_CORRIGER, K_PROPOSER,
    K_PALETTE, K_ALLER_FICHIER, K_ALLER_REPERE, K_ALLER_LIGNE, K_COTE, K_PANNEAU, K_THEME, K_GRAND, K_PETIT, K_NORMAL,
    K_ONGLET_SUIVANT, K_ONGLET_PRECEDENT,
    K_LANCER, K_DEBOGUER, K_ARRETER, K_CONTINUER, K_PAS, K_POINT, K_CONSTRUIRE, K_PROBLEME_SUIVANT,
    K_EXEMPLE, K_GUIDE, K_MAJ, K_MAJ_AUTO, K_INSTALLER, K_JOURNAL, K_APROPOS,
    /* pas dans les menus */
    K_BLOC, K_MENU, K_ONGLET, K_FERMER_ONGLET, K_ENTREE, K_REPERE, K_ONGLET_PANNEAU, K_PROBLEME, K_CORRIGER_FAUTE,
    K_PROPOSITION, K_CHOIX, K_RECENT, K_EFFACER_RECENTS, K_AVIS, K_FERMER_AVIS, K_DEFIL, K_ERREUR, K_CHAMP, K_GOUTTIERE,
    K_BORD_COTE, K_BORD_PANNEAU, K_EFFACER_SORTIE, K_COPIER_SORTIE, K_FERMER_RECHERCHE, K_CASSE, K_REMPLACER_UN,
    K_REMPLACER_TOUT, K_VOIR_EXE, K_VOIR_VERSION, K_REMONTER, K_SIGNATURE
};
enum { CTRL = 1, MAJ = 2, ALT = 4 };
enum { MENU_FICHIER, MENU_EDITION, MENU_AFFICHAGE, MENU_PROGRAMME, MENU_AIDE, NB_MENUS };
static const wchar_t *const MENUS[NB_MENUS] = {L"Fichier", L"Édition", L"Affichage", L"Programme", L"Aide"};

typedef struct { int id, menu; const wchar_t *nom, *raccourci; int touche, avec; } Commande;
static const Commande COMMANDES[] = {
    {K_NOUVEAU, MENU_FICHIER, L"Nouveau programme", L"Ctrl+N", 'N', CTRL},
    {K_OUVRIR, MENU_FICHIER, L"Ouvrir un fichier...", L"Ctrl+O", 'O', CTRL},
    {K_DOSSIER, MENU_FICHIER, L"Ouvrir un dossier...", L"", 0, 0},
    {K_RECENTS, MENU_FICHIER, L"Fichiers récents", L"", 0, 0},
    {0, MENU_FICHIER, 0, 0, 0, 0},
    {K_ENREGISTRER, MENU_FICHIER, L"Enregistrer", L"Ctrl+S", 'S', CTRL},
    {K_ENREGISTRER_SOUS, MENU_FICHIER, L"Enregistrer sous...", L"Ctrl+Maj+S", 'S', CTRL | MAJ},
    {0, MENU_FICHIER, 0, 0, 0, 0},
    {K_FERMER, MENU_FICHIER, L"Fermer l'onglet", L"Ctrl+W", 'W', CTRL},
    {K_QUITTER, MENU_FICHIER, L"Quitter", L"Alt+F4", 0, 0},
    {K_ANNULER, MENU_EDITION, L"Annuler", L"Ctrl+Z", 'Z', CTRL},
    {K_RETABLIR, MENU_EDITION, L"Rétablir", L"Ctrl+Y", 'Y', CTRL},
    {0, MENU_EDITION, 0, 0, 0, 0},
    {K_COUPER, MENU_EDITION, L"Couper", L"Ctrl+X", 'X', CTRL},
    {K_COPIER, MENU_EDITION, L"Copier", L"Ctrl+C", 'C', CTRL},
    {K_COLLER, MENU_EDITION, L"Coller", L"Ctrl+V", 'V', CTRL},
    {K_TOUT, MENU_EDITION, L"Tout sélectionner", L"Ctrl+A", 'A', CTRL},
    {0, MENU_EDITION, 0, 0, 0, 0},
    {K_CHERCHER, MENU_EDITION, L"Rechercher", L"Ctrl+F", 'F', CTRL},
    {K_REMPLACER, MENU_EDITION, L"Remplacer", L"Ctrl+H", 'H', CTRL},
    {K_SUIVANT, MENU_EDITION, L"Résultat suivant", L"F3", VK_F3, 0},
    {K_PRECEDENT, MENU_EDITION, L"Résultat précédent", L"Maj+F3", VK_F3, MAJ},
    {0, MENU_EDITION, 0, 0, 0, 0},
    {K_COMMENTER, MENU_EDITION, L"Mettre ou retirer en commentaire", L"Ctrl+:", VK_OEM_2, CTRL},
    {K_DUPLIQUER, MENU_EDITION, L"Dupliquer la ligne", L"Ctrl+D", 'D', CTRL},
    {K_MONTER, MENU_EDITION, L"Monter la ligne", L"Alt+Haut", VK_UP, ALT},
    {K_DESCENDRE, MENU_EDITION, L"Descendre la ligne", L"Alt+Bas", VK_DOWN, ALT},
    {K_SUPPRIMER, MENU_EDITION, L"Supprimer la ligne", L"Ctrl+Maj+K", 'K', CTRL | MAJ},
    {0, MENU_EDITION, 0, 0, 0, 0},
    {K_PROPOSER, MENU_EDITION, L"Proposer la suite", L"Ctrl+Espace", VK_SPACE, CTRL},
    {K_CORRIGER, MENU_EDITION, L"Corriger la faute de la ligne", L"Alt+Entrée", VK_RETURN, ALT},
    {K_PALETTE, MENU_AFFICHAGE, L"Toutes les commandes", L"Ctrl+Maj+P", 'P', CTRL | MAJ},
    {K_ALLER_FICHIER, MENU_AFFICHAGE, L"Aller à un fichier", L"Ctrl+P", 'P', CTRL},
    {K_ALLER_REPERE, MENU_AFFICHAGE, L"Aller à une fonction", L"Ctrl+Maj+O", 'O', CTRL | MAJ},
    {K_ALLER_LIGNE, MENU_AFFICHAGE, L"Aller à une ligne", L"Ctrl+G", 'G', CTRL},
    {K_PROBLEME_SUIVANT, MENU_AFFICHAGE, L"Aller à la faute suivante", L"F8", VK_F8, 0},
    {0, MENU_AFFICHAGE, 0, 0, 0, 0},
    {K_COTE, MENU_AFFICHAGE, L"Afficher les fichiers", L"Ctrl+B", 'B', CTRL},
    {K_PANNEAU, MENU_AFFICHAGE, L"Afficher le résultat", L"Ctrl+J", 'J', CTRL},
    {K_THEME, MENU_AFFICHAGE, L"Passer du thème sombre au clair", L"", 0, 0},
    {0, MENU_AFFICHAGE, 0, 0, 0, 0},
    {K_GRAND, MENU_AFFICHAGE, L"Agrandir le texte", L"Ctrl++", VK_OEM_PLUS, CTRL},
    {K_PETIT, MENU_AFFICHAGE, L"Réduire le texte", L"Ctrl+-", VK_OEM_MINUS, CTRL},
    {K_NORMAL, MENU_AFFICHAGE, L"Taille normale", L"Ctrl+0", '0', CTRL},
    {K_LANCER, MENU_PROGRAMME, L"Lancer", L"F5", VK_F5, 0},
    {K_DEBOGUER, MENU_PROGRAMME, L"Déboguer pas à pas", L"F6", VK_F6, 0},
    {K_ARRETER, MENU_PROGRAMME, L"Arrêter", L"Maj+F5", VK_F5, MAJ},
    {0, MENU_PROGRAMME, 0, 0, 0, 0},
    {K_POINT, MENU_PROGRAMME, L"Mettre ou retirer un point d'arrêt", L"F9", VK_F9, 0},
    {K_PAS, MENU_PROGRAMME, L"Ligne suivante", L"F10", VK_F10, 0},
    {K_CONTINUER, MENU_PROGRAMME, L"Continuer jusqu'au point d'arrêt", L"F7", VK_F7, 0},
    {0, MENU_PROGRAMME, 0, 0, 0, 0},
    {K_CONSTRUIRE, MENU_PROGRAMME, L"Créer un .exe...", L"Ctrl+Maj+B", 'B', CTRL | MAJ},
    {K_EXEMPLE, MENU_AIDE, L"Ouvrir un exemple", L"", 0, 0},
    {K_GUIDE, MENU_AIDE, L"Documentation", L"F1", VK_F1, 0},
    {0, MENU_AIDE, 0, 0, 0, 0},
    {K_MAJ, MENU_AIDE, L"Rechercher une mise à jour", L"", 0, 0},
    {K_MAJ_AUTO, MENU_AIDE, L"Mises à jour automatiques", L"", 0, 0},
    {K_JOURNAL, MENU_AIDE, L"Voir le journal", L"", 0, 0},
    {K_APROPOS, MENU_AIDE, L"À propos", L"", 0, 0},
    {K_ONGLET_SUIVANT, -1, L"Onglet suivant", L"Ctrl+Tab", VK_TAB, CTRL},
    {K_ONGLET_PRECEDENT, -1, L"Onglet précédent", L"Ctrl+Maj+Tab", VK_TAB, CTRL | MAJ},
    /* secondes touches */
    {K_RETABLIR, -2, 0, 0, 'Z', CTRL | MAJ}, {K_COMMENTER, -2, 0, 0, VK_OEM_2, CTRL | MAJ}, {K_COMMENTER, -2, 0, 0, VK_DIVIDE, CTRL},
    {K_GRAND, -2, 0, 0, VK_ADD, CTRL}, {K_GRAND, -2, 0, 0, VK_OEM_PLUS, CTRL | MAJ}, {K_PETIT, -2, 0, 0, VK_SUBTRACT, CTRL},
    {K_NORMAL, -2, 0, 0, VK_NUMPAD0, CTRL}, {K_FERMER, -2, 0, 0, VK_F4, CTRL},
};
#define NB_COMMANDES ((int)(sizeof(COMMANDES) / sizeof(*COMMANDES)))

static void executer(int commande, int valeur);
static void redessiner(void) { InvalidateRect(g_fenetre, NULL, FALSE); }
static Doc *doc(void) { return g_docs[g_actif_doc]; }
static int entre(int x, int bas, int haut) { return x > haut ? (haut < bas ? bas : haut) : x < bas ? bas : x; }
static BOOL enfoncee(int touche) { return GetKeyState(touche) < 0; }
static const wchar_t *nom_de(const wchar_t *chemin) {
    const wchar_t *b = wcsrchr(chemin, L'\\');
    return b ? b + 1 : chemin;
}

static BOOL possible(int commande) {
    switch (commande) {
        case K_LANCER: case K_DEBOGUER: case K_CONSTRUIRE: return !processus_actif();
        case K_ARRETER: return processus_actif();
        case K_CONTINUER: case K_PAS: return g_dbg == D_PAUSE;
        case K_ANNULER: return doc()->t.ici > 0;
        case K_RETABLIR: return doc()->t.ici < doc()->t.nb_modifs;
        case K_RECENTS: return g_nb_recents > 0;
        case K_CORRIGER: case K_PROBLEME_SUIVANT: return doc()->nb_fautes > 0;
        case K_MAJ: case K_MAJ_AUTO: return !du_store();
        default: return TRUE;
    }
}

/* ------------------------------------------------------------------ */
/* messages                                                           */

static void avis(int commande, const wchar_t *bouton, const wchar_t *format, ...) {
    va_list args;
    va_start(args, format);
    _vsnwprintf(g_avis, 255, format, args);
    va_end(args);
    g_avis[255] = 0;
    formater(g_avis_bouton, 40, L"%s", bouton ? bouton : L"");
    g_avis_commande = commande;
    SetTimer(g_fenetre, M_AVIS, bouton ? 12000 : 5000, NULL);
    redessiner();
}

static int demander(const wchar_t *titre, const wchar_t *texte, const wchar_t *oui, const wchar_t *non, PCWSTR icone) {
    TASKDIALOG_BUTTON b[2] = {{IDYES, oui}, {IDNO, non}};
    TASKDIALOGCONFIG c = {.cbSize = sizeof(c), .hwndParent = g_fenetre, .dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW,
                          .dwCommonButtons = TDCBF_CANCEL_BUTTON, .pszWindowTitle = NOM_EDITEUR, .pszMainInstruction = titre, .pszContent = texte,
                          .cButtons = non ? 2 : 1, .pButtons = b, .nDefaultButton = IDYES};
    c.pszMainIcon = icone;
    int choisi = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&c, &choisi, NULL, NULL))) {
        choisi = MessageBoxW(g_fenetre, texte, titre, non ? MB_YESNOCANCEL : MB_OKCANCEL);
        if (choisi == IDOK) choisi = IDYES;
    }
    return choisi;
}

/* ------------------------------------------------------------------ */
/* documents                                                          */

static void titre(void) {
    static wchar_t dernier[MAX_PATH + 40];
    wchar_t t[MAX_PATH + 40];
    formater(t, MAX_PATH + 40, L"%s%s - %s", texte_modifie(&doc()->t) ? L"\x2022 " : L"", doc()->nom, NOM_EDITEUR);
    if (!wcscmp(t, dernier)) return;
    wcscpy(dernier, t);
    SetWindowTextW(g_fenetre, t);
}

static void fautes_vider(Doc *d) {
    for (int i = 0; i < d->nb_fautes; i++) { free(d->fautes[i].message); free(d->fautes[i].correction); }
    free(d->fautes);
    d->fautes = NULL;
    d->nb_fautes = 0;
    g_faute_vue = -1;
}
static Faute *faute_ajouter(Doc *d, int ligne, const wchar_t *message, const wchar_t *correction) {
    Faute *f = allouer((size_t)(d->nb_fautes + 1) * sizeof(Faute));
    if (d->nb_fautes) memcpy(f, d->fautes, (size_t)d->nb_fautes * sizeof(Faute));
    free(d->fautes);
    d->fautes = f;
    f += d->nb_fautes++;
    f->ligne = ligne;
    f->message = _wcsdup(message);
    f->message[0] = wcsncmp(message, L"ecrivez", 7) ? (wchar_t)towupper(f->message[0]) : L'É';
    f->correction = correction && *correction ? _wcsdup(correction) : NULL;
    return f;
}
static int faute_de(const Doc *d, int ligne) {
    for (int i = 0; i < d->nb_fautes; i++) if (d->fautes[i].ligne == ligne) return i;
    return -1;
}

static void verifier_bientot(void) { SetTimer(g_fenetre, M_VERIFIER, 350, NULL); }

static void fermer_suggestions(void) { g_nb_props = 0; g_a_signature = FALSE; g_prop_choisie = FALSE; }

static int vue_code(void) { return g_r.code.bottom - g_r.code.top; }
static int gouttiere(const Doc *d) {
    int chiffres = 3;
    for (int n = d->t.nb; n >= 1000; n /= 10) chiffres++;
    return dp(26) + chiffres * g_car + dp(18);
}
static void montrer_curseur(BOOL au_milieu) {
    Doc *d = doc();
    int h = vue_code(), l = g_r.code.right - g_r.code.left - gouttiere(d) - dp(20);
    int y = d->t.curseur.l * g_ligne, x = d->t.curseur.c * g_car;
    if (h <= 0) return;
    if (au_milieu && (y < d->y || y + g_ligne > d->y + h)) d->y = y - h / 2;
    if (y < d->y) d->y = y;
    if (y + g_ligne > d->y + h) d->y = y + g_ligne - h;
    if (x < d->x) d->x = x - 4 * g_car;
    if (x + g_car * 2 > d->x + l) d->x = x + g_car * 6 - l;
    if (d->x < 0) d->x = 0;
    if (d->y < 0) d->y = 0;
}

static void activer(int i) {
    if (i < 0 || i >= g_nb_docs) return;
    g_actif_doc = i;
    g_foyer = F_CODE;
    fermer_suggestions();
    g_faute_vue = -1;
    verifier_bientot();
    titre();
    redessiner();
}

static Doc *doc_nouveau(const wchar_t *nom) {
    if (g_nb_docs == DOCS_MAX) { avis(0, NULL, L"Trop d'onglets ouverts : fermez-en un."); return NULL; }
    Doc *d = allouer(sizeof(Doc));
    texte_charger(&d->t, NULL, 0);
    formater(d->nom, MAX_PATH, L"%s", nom);
    g_docs[g_nb_docs++] = d;
    activer(g_nb_docs - 1);
    return d;
}

static void doc_retirer(int i) {
    Doc *d = g_docs[i];
    if (g_dbg_doc == d) { processus_arreter(); g_dbg_doc = NULL; }
    if (g_verif_doc == d) g_verif_doc = NULL;
    fautes_vider(d);
    texte_liberer(&d->t);
    free(d);
    memmove(g_docs + i, g_docs + i + 1, (size_t)(--g_nb_docs - i) * sizeof(*g_docs));
    if (g_actif_doc > i || g_actif_doc == g_nb_docs) g_actif_doc--;
    if (g_actif_doc < 0) g_actif_doc = 0;
}

static BOOL cache(const WIN32_FIND_DATAW *d) {
    return d->cFileName[0] == L'.' || (d->dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM));
}
static BOOL fini_par(const wchar_t *s, const wchar_t *fin) {
    size_t n = wcslen(s), k = wcslen(fin);
    return n >= k && !_wcsicmp(s + n - k, fin);
}
static int ouvert(const wchar_t *dossier) {
    for (int i = 0; i < g_nb_ouverts; i++) if (!_wcsicmp(g_ouverts[i], dossier)) return i;
    return -1;
}

static void arbre_remplir(const wchar_t *dossier, int niveau) {
    static const wchar_t *const LISIBLES[] = {L".elg", L".txt", L".md", L".json", L".csv", L".html", L".css"};
    wchar_t motif[MAX_PATH];
    if (niveau > 8 || wcslen(dossier) > MAX_PATH - 4) return;
    formater(motif, MAX_PATH, L"%s\\*", dossier);
    for (int passe = 0; passe < 2; passe++) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW(motif, &d);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            BOOL est_dossier = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, lisible = est_dossier;
            for (int i = 0; i < 7 && !lisible; i++) lisible = fini_par(d.cFileName, LISIBLES[i]);
            if (est_dossier == passe || !lisible || cache(&d) || g_nb_arbre == ENTREES_MAX) continue;
            if (wcslen(dossier) + wcslen(d.cFileName) + 2 > MAX_PATH) continue;
            Entree *e = &g_arbre[g_nb_arbre++];
            formater(e->chemin, MAX_PATH, L"%s\\%s", dossier, d.cFileName);
            e->niveau = (short)niveau;
            e->dossier = (BYTE)est_dossier;
            e->ouvert = est_dossier && ouvert(e->chemin) >= 0;
            if (e->ouvert && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) arbre_remplir(e->chemin, niveau + 1);
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
}
static void arbre_relire(void) {
    g_nb_arbre = 0;
    if (g_dossier[0]) arbre_remplir(g_dossier, 0);
}
static void arbre_choisir(const wchar_t *dossier) {
    formater(g_dossier, MAX_PATH, L"%s", dossier);
    size_t n = wcslen(g_dossier);
    if (n && g_dossier[n - 1] == L'\\') g_dossier[n - 1] = 0;
    g_cote_y = 0;
    arbre_relire();
}
static void dossier_de(const wchar_t *chemin, wchar_t *dossier) {
    formater(dossier, MAX_PATH, L"%s", chemin);
    wchar_t *b = wcsrchr(dossier, L'\\');
    if (b) *b = 0;
}

static void doc_situer(Doc *d, const wchar_t *chemin) {
    formater(d->chemin, MAX_PATH, L"%s", chemin);
    formater(d->nom, MAX_PATH, L"%s", nom_de(chemin));
    d->date = fichier_date(chemin);
    recents_ajouter(chemin);
    size_t n = wcslen(g_dossier);
    if (n && !_wcsnicmp(g_dossier, chemin, n) && chemin[n] == L'\\') arbre_relire();
    else {
        wchar_t dossier[MAX_PATH];
        dossier_de(chemin, dossier);
        arbre_choisir(dossier);
    }
}

static BOOL vierge(const Doc *d) { return !d->chemin[0] && !d->t.nb_modifs && d->t.nb == 1 && !d->t.lignes[0].n; }

/* modele : le contenu seul, sans lien avec le fichier (exemples). */
static BOOL doc_ouvrir(const wchar_t *demande, BOOL modele) {
    wchar_t chemin[MAX_PATH];
    DWORD k = GetFullPathNameW(demande, MAX_PATH, chemin, NULL);
    if (!k || k >= MAX_PATH) { avis(0, NULL, L"Ce chemin est trop long."); return FALSE; }
    for (int i = 0; i < g_nb_docs && !modele; i++)
        if (!_wcsicmp(g_docs[i]->chemin, chemin)) { activer(i); return TRUE; }
    int n = 0;
    wchar_t *s = fichier_lire(chemin, &n);
    if (!s) {
        journaliser(L"Ouverture impossible (code %lu) : %s", (unsigned long)GetLastError(), chemin);
        avis(0, NULL, L"Impossible d'ouvrir %s", nom_de(chemin));
        return FALSE;
    }
    if (wmemchr(s, 0, (size_t)n)) { /* l'enregistrer l'abimerait */
        free(s);
        avis(0, NULL, L"%s n'est pas un fichier texte.", nom_de(chemin));
        return FALSE;
    }
    Doc *d = g_nb_docs && vierge(doc()) ? doc() : doc_nouveau(nom_de(chemin));
    if (d) {
        texte_charger(&d->t, s, n);
        if (modele) formater(d->nom, MAX_PATH, L"%s", nom_de(chemin));
        else doc_situer(d, chemin);
        activer(g_actif_doc);
    }
    free(s);
    return d != NULL;
}

static BOOL doc_ecrire(Doc *d, const wchar_t *chemin) {
    int n;
    u16 *s = texte_tout(&d->t, d->t.crlf, &n);
    BOOL ok = fichier_ecrire(chemin, s, n);
    free(s);
    return ok;
}

static BOOL choisir_fichier(BOOL ecrire, const wchar_t *genres, const wchar_t *extension, wchar_t *chemin) {
    OPENFILENAMEW o = {.lStructSize = sizeof(o), .hwndOwner = g_fenetre, .lpstrFilter = genres, .lpstrFile = chemin, .nMaxFile = MAX_PATH,
                       .lpstrDefExt = extension, .Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | (ecrire ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST)};
    o.lpstrInitialDir = g_dossier[0] ? g_dossier : NULL;
    return ecrire ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
}
#define GENRES_ELG L"Programme Easy Language (*.elg)\0*.elg\0Tous les fichiers\0*.*\0"

static BOOL doc_enregistrer(Doc *d, BOOL ailleurs) {
    wchar_t chemin[MAX_PATH];
    formater(chemin, MAX_PATH, L"%s", d->chemin[0] ? d->chemin : d->nom);
    if ((ailleurs || !d->chemin[0]) && !choisir_fichier(TRUE, GENRES_ELG, L"elg", chemin)) return FALSE;
    if (!doc_ecrire(d, chemin)) {
        demander(L"Impossible d'enregistrer", L"Le fichier est peut-être ouvert ailleurs, ou ce dossier est protégé. Essayez \"Enregistrer sous\" dans un autre dossier.",
                 L"Compris", NULL, TD_ERROR_ICON);
        return FALSE;
    }
    texte_enregistre(&d->t);
    if (_wcsicmp(chemin, d->chemin)) doc_situer(d, chemin);
    else d->date = fichier_date(chemin);
    titre();
    redessiner();
    return TRUE;
}

/* Faux si l'on renonce. */
static BOOL doc_quitter(int i) {
    Doc *d = g_docs[i];
    if (!texte_modifie(&d->t)) return TRUE;
    activer(i);
    UpdateWindow(g_fenetre);
    wchar_t question[MAX_PATH + 60];
    formater(question, MAX_PATH + 60, L"Enregistrer les changements de %s ?", d->nom);
    int r = demander(question, L"Sinon, ce que vous avez écrit depuis le dernier enregistrement sera perdu.", L"Enregistrer", L"Ne pas enregistrer", NULL);
    return r == IDYES ? doc_enregistrer(d, FALSE) : r == IDNO;
}
static void doc_fermer(int i) {
    if (i < 0 || i >= g_nb_docs || !doc_quitter(i)) return;
    doc_retirer(i);
    if (!g_nb_docs) doc_nouveau(L"sans titre.elg");
    activer(g_actif_doc);
}

static void docs_relire(void) {
    static BOOL occupe; /* la question redonne la main a la fenetre */
    if (occupe) return;
    occupe = TRUE;
    for (int i = 0; i < g_nb_docs; i++) {
        Doc *d = g_docs[i];
        FILETIME f = d->chemin[0] ? fichier_date(d->chemin) : d->date;
        if (!CompareFileTime(&f, &d->date) || (!f.dwLowDateTime && !f.dwHighDateTime)) continue;
        d->date = f;
        if (texte_modifie(&d->t)) {
            wchar_t q[MAX_PATH + 60];
            formater(q, MAX_PATH + 60, L"%s a été changé par un autre programme", d->nom);
            if (demander(q, L"Vous l'avez aussi modifié ici. Quelle version garder ?", L"Garder la mienne", L"Prendre l'autre", TD_WARNING_ICON) != IDNO) continue;
        }
        int n;
        wchar_t *s = fichier_lire(d->chemin, &n);
        if (!s) continue;
        if (wmemchr(s, 0, (size_t)n)) {
            free(s);
            avis(0, NULL, L"%s n'est plus un fichier texte : votre version est gardée ici.", d->nom);
            continue;
        }
        Pos p = d->t.curseur;
        texte_charger(&d->t, s, n);
        fautes_vider(d);
        int k = 0;
        for (int j = 0; j < d->nb_points; j++) if (d->points[j] < d->t.nb) d->points[k++] = d->points[j];
        d->nb_points = k;
        texte_placer(&d->t, p, 0);
        free(s);
    }
    arbre_relire();
    occupe = FALSE;
    titre();
    verifier_bientot();
    redessiner();
}

/* ------------------------------------------------------------------ */
/* modification du code                                               */

static char *lire_module(const char *nom, void *donnee) {
    static struct { char nom[64]; char *s; } garde[64];
    static int nb;
    const Doc *d = donnee;
    if (strspn(nom, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != strlen(nom) || strlen(nom) > 60) return NULL;
    if (d->chemin[0]) { /* module pose a cote du programme */
        wchar_t dossier[MAX_PATH], chemin[MAX_PATH];
        dossier_de(d->chemin, dossier);
        formater(chemin, MAX_PATH, L"%s\\%hs.elg", dossier, nom);
        int n;
        wchar_t *s = fichier_lire(chemin, &n);
        if (s) {
            char *u = en_utf8(s, n);
            free(s);
            return u;
        }
    }
    int i = 0;
    while (i < nb && strcmp(garde[i].nom, nom)) i++;
    if (i == nb) {
        wchar_t *s = biblio_lire(nom);
        if (!s || nb == 64) { free(s); return NULL; }
        snprintf(garde[i].nom, 64, "%s", nom);
        garde[i].s = en_utf8(s, -1);
        free(s);
        nb++;
    }
    return _strdup(garde[i].s);
}

static void proposer(BOOL demande) {
    Doc *d = doc();
    g_prop = g_prop_haut = 0;
    g_prop_choisie = demande;
    g_nb_props = texte_proposer(&d->t, g_modules, lire_module, d, g_props, PROPOSITIONS_MAX, &g_prop_debut);
    Ligne *l = &d->t.lignes[d->t.curseur.l];
    BOOL apres_point = g_prop_debut > 0 && l->n >= g_prop_debut && l->t[g_prop_debut - 1] == '.';
    if (!demande && d->t.curseur.c == g_prop_debut && !apres_point) g_nb_props = 0;
}
static void signer(void) { g_a_signature = texte_signature(&doc()->t, lire_module, doc(), &g_signature, &g_argument); }

static void curseur_bouge(void) {
    montrer_curseur(FALSE);
    if (g_a_signature) signer();
    g_faute_vue = -1;
    redessiner();
}

/* A appeler apres un changement : v et nb d'avant, l premiere ligne touchee. */
static void change(Doc *d, unsigned v, int nb, int l) {
    montrer_curseur(FALSE);
    redessiner();
    if (d->t.version == v) return;
    int ecart = d->t.nb - nb;
    if (d->t.curseur.l < l) l = d->t.curseur.l;
    if (ecart) {
        int k = 0;
        for (int i = 0; i < d->nb_points; i++) {
            int p = d->points[i];
            if (p > l) { if (p + ecart <= l) continue; p += ecart; }
            d->points[k++] = p;
        }
        d->nb_points = k;
        k = 0;
        for (int i = 0; i < d->nb_fautes; i++) {
            Faute f = d->fautes[i];
            if (f.ligne > l && f.ligne + ecart <= l) { free(f.message); free(f.correction); continue; } /* ligne effacee */
            if (f.ligne > l) f.ligne += ecart;
            d->fautes[k++] = f;
        }
        d->nb_fautes = k;
    }
    g_faute_vue = -1;
    titre();
    verifier_bientot();
}
#define MODIFIER(action) do { \
    Doc *d = doc(); Pos a_, b_; texte_bornes(&d->t, &a_, &b_); \
    unsigned v_ = d->t.version; int nb_ = d->t.nb; \
    action; change(d, v_, nb_, a_.l); } while (0)

static void aller(Doc *d, int ligne, int colonne) {
    for (int i = 0; i < g_nb_docs; i++) if (g_docs[i] == d && i != g_actif_doc) activer(i);
    Ligne *l = &doc()->t.lignes[entre(ligne, 0, doc()->t.nb - 1)];
    if (colonne < 0) for (colonne = 0; colonne < l->n && l->t[colonne] == ' ';) colonne++;
    texte_placer(&doc()->t, (Pos){ligne, colonne}, 0);
    g_foyer = F_CODE;
    fermer_suggestions();
    montrer_curseur(TRUE);
    redessiner();
}

static void corriger(int i) {
    Doc *d = doc();
    if (i < 0 || i >= d->nb_fautes || !d->fautes[i].correction) {
        avis(0, NULL, i < 0 ? L"Pas de faute sur cette ligne." : L"Pas de correction connue pour cette faute : lisez le message.");
        return;
    }
    int ligne = d->fautes[i].ligne;
    if (ligne >= d->t.nb) return;
    wchar_t *c = d->fautes[i].correction;
    Ligne *l = &d->t.lignes[ligne];
    int retrait = 0;
    while (retrait < l->n && l->t[retrait] == ' ') retrait++;
    int debut = c[0] == L' ' ? 0 : retrait; /* correction donnee avec ou sans le retrait */
    texte_placer(&d->t, (Pos){ligne, l->n}, 0);
    MODIFIER(texte_grouper(&d->t); texte_remplacer(&d->t, (Pos){ligne, debut}, (Pos){ligne, l->n}, c, (int)wcslen(c)); texte_degrouper(&d->t));
    fautes_vider(d);
    texte_placer(&d->t, (Pos){ligne, d->t.lignes[ligne].n}, 0);
    g_foyer = F_CODE;
}

/* Partie fautive d'une ligne : le mot cite dans le message, sinon tout. */
static void etendue(const Doc *d, const Faute *f, int *de, int *a) {
    const Ligne *l = &d->t.lignes[f->ligne];
    *de = 0;
    while (*de < l->n && l->t[*de] == ' ') (*de)++;
    *a = l->n;
    const wchar_t *g = wcschr(f->message, L'\''), *h = g ? wcschr(g + 1, L'\'') : NULL;
    int k = h ? (int)(h - g) - 1 : 0;
    for (int c = *de; k > 0 && c + k <= l->n; c++)
        if (!wmemcmp((const wchar_t *)l->t + c, g + 1, (size_t)k)) { *de = c; *a = c + k; break; }
    if (*a <= *de) *a = *de + 1;
}

/* ------------------------------------------------------------------ */
/* execution                                                          */

static void sortie_ecrire(const wchar_t *s, int n) {
    if (n < 0) n = (int)wcslen(s);
    if (n) texte_ajouter(&g_sortie, s, n, SORTIE_MAX);
    if (g_sortie_suit) g_sortie_y = 1 << 30; /* ramene au bas lors du dessin */
    redessiner();
}

static void panneau_montrer(int onglet) {
    g_panneau = TRUE;
    g_onglet_panneau = onglet;
    redessiner();
}

static void dbg_dire(const wchar_t *s) { processus_repondre(s); }

static void dbg_avancer(const wchar_t *ordre) {
    if (g_dbg != D_PAUSE) return;
    g_dbg = D_COURT;
    g_dbg_ligne = -1;
    g_foyer = F_SAISIE;
    formater(g_etat_execution, 160, L"En cours...");
    dbg_dire(ordre);
    redessiner();
}

static BOOL parmi(const int *t, int n, int x) {
    for (int i = 0; i < n; i++) if (t[i] == x) return TRUE;
    return FALSE;
}
/* Transmet les points d'arret changes depuis le dernier arret. */
static int dbg_regler(void) {
    int n = 0;
    wchar_t s[32];
    if (!g_dbg_doc) return 0;
    for (int i = 0; i < g_dbg_nb_envoyes; i++)
        if (!parmi(g_dbg_doc->points, g_dbg_doc->nb_points, g_dbg_envoyes[i])) { formater(s, 32, L"br %d", g_dbg_envoyes[i] + 1); dbg_dire(s); n++; }
    for (int i = 0; i < g_dbg_doc->nb_points; i++)
        if (!parmi(g_dbg_envoyes, g_dbg_nb_envoyes, g_dbg_doc->points[i])) { formater(s, 32, L"ba %d", g_dbg_doc->points[i] + 1); dbg_dire(s); n++; }
    g_dbg_nb_envoyes = g_dbg_doc->nb_points;
    memcpy(g_dbg_envoyes, g_dbg_doc->points, sizeof(g_dbg_envoyes));
    return n;
}

static void flux_avancer(size_t n) {
    g_flux_n -= n;
    memmove(g_flux, g_flux + n, (g_flux_n + 1) * sizeof(wchar_t));
}
static BOOL debute(const wchar_t *s, const wchar_t *par) { return !wcsncmp(s, par, wcslen(par)); }

/* Separe ce que dit le debogueur de ce qu'affiche le programme. */
static void dbg_lire(void) {
    static const wchar_t *const INVITE = L"(debogueur) ", *const FLECHE = L"-> ligne ";
    static const wchar_t *const TITRES[] = {L"=== Debogueur Easy Language ===", L"=== programme termine ===", L"=== execution arretee"};
    while (g_flux_n) {
        if (g_dbg == D_INVITE || g_dbg == D_VARIABLES || g_dbg == D_REGLE) {
            wchar_t *p = wcsstr(g_flux, INVITE);
            if (!p) return;
            if (g_dbg == D_VARIABLES) texte_charger(&g_variables, g_flux, (int)(p - g_flux));
            flux_avancer((size_t)(p - g_flux) + wcslen(INVITE));
            if (g_dbg == D_INVITE) { g_dbg = D_VARIABLES; dbg_dire(L"v"); continue; }
            if (g_dbg == D_VARIABLES) { g_dbg_attend = dbg_regler(); g_dbg = g_dbg_attend ? D_REGLE : D_PAUSE; }
            else if (--g_dbg_attend == 0) g_dbg = D_PAUSE;
            if (g_dbg == D_PAUSE) {
                formater(g_etat_execution, 160, L"En pause à la ligne %d", g_dbg_ligne + 1);
                panneau_montrer(O_VARIABLES);
                if (g_dbg_doc) aller(g_dbg_doc, g_dbg_ligne, -1);
            }
            continue;
        }
        wchar_t *fin = wcschr(g_flux, L'\n');
        size_t n = fin ? (size_t)(fin - g_flux) + 1 : g_flux_n;
        BOOL titre_dbg = FALSE, peut_etre = !wcsncmp(g_flux, FLECHE, g_flux_n);
        for (int i = 0; i < 3; i++) {
            titre_dbg |= debute(g_flux, TITRES[i]);
            peut_etre |= !wcsncmp(g_flux, TITRES[i], g_flux_n);
        }
        if (debute(g_flux, FLECHE) || titre_dbg) {
            if (!fin) return;
            if (!titre_dbg) { g_dbg_ligne = _wtoi(g_flux + wcslen(FLECHE)) - 1; g_dbg = D_INVITE; }
        } else {
            if (!fin && peut_etre) return;
            sortie_ecrire(g_flux, (int)n);
        }
        flux_avancer(n);
    }
}

static void sortie_recevoir(wchar_t *s) {
    size_t k = 0;
    for (wchar_t *p = s; *p; p++) if (*p != L'\r') s[k++] = *p;
    s[k] = 0;
    if (g_dbg == D_ETEINT) { sortie_ecrire(s, (int)k); return; }
    wchar_t *plus = allouer((g_flux_n + k + 1) * sizeof(wchar_t));
    if (g_flux_n) memcpy(plus, g_flux, g_flux_n * sizeof(wchar_t));
    memcpy(plus + g_flux_n, s, k * sizeof(wchar_t));
    free(g_flux);
    g_flux = plus;
    g_flux_n += k;
    dbg_lire();
}

/* Fichier a executer : le document lui-meme, ou une copie s'il n'a pas de nom. */
static BOOL preparer(Doc *d, wchar_t *chemin) {
    if (d->chemin[0]) {
        if (texte_modifie(&d->t) && !doc_enregistrer(d, FALSE)) return FALSE;
        wcscpy(chemin, d->chemin);
        return TRUE;
    }
    wchar_t temp[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, temp);
    if (!n || n > MAX_PATH - 80) return doc_enregistrer(d, FALSE) && wcscpy(chemin, d->chemin);
    wcscat(temp, L"EasyLanguage");
    CreateDirectoryW(temp, NULL);
    formater(chemin, MAX_PATH, L"%s\\%s", temp, wcslen(d->nom) < 60 ? d->nom : L"sans titre.elg");
    if (doc_ecrire(d, chemin)) return TRUE;
    avis(0, NULL, L"Impossible d'écrire le fichier provisoire. Enregistrez d'abord votre programme.");
    return FALSE;
}

static void lancer(Tache tache) {
    Doc *d = doc();
    wchar_t chemin[MAX_PATH], suite[600] = L"";
    if (processus_actif()) { avis(K_ARRETER, L"Arrêter", L"Un programme tourne déjà."); return; }
    if (vierge(d)) { avis(K_EXEMPLE, L"Voir un exemple", L"Écrivez d'abord un programme."); return; }
    if (tache == CONSTRUIRE) {
        formater(g_exe, MAX_PATH, L"%s", d->chemin[0] ? d->chemin : d->nom);
        wchar_t *point_ = wcsrchr(g_exe, L'.');
        if (point_ && point_ > nom_de(g_exe)) *point_ = 0;
        if (wcslen(g_exe) < MAX_PATH - 5) wcscat(g_exe, L".exe");
        if (!choisir_fichier(TRUE, L"Programme Windows (*.exe)\0*.exe\0", L"exe", g_exe)) return;
    }
    if (!preparer(d, chemin)) return;
    if (tache == CONSTRUIRE) formater(suite, 600, L"%s", g_exe);
    if (tache == DEBOGUER) {
        for (int i = 0; i < d->nb_points; i++) { wchar_t n[16]; formater(n, 16, L" %d", d->points[i] + 1); wcscat(suite, n); }
        g_dbg_nb_envoyes = d->nb_points;
        memcpy(g_dbg_envoyes, d->points, sizeof(g_dbg_envoyes));
    }
    texte_charger(&g_sortie, NULL, 0);
    texte_charger(&g_variables, NULL, 0);
    g_sortie_y = 0;
    g_sortie_suit = TRUE;
    g_flux_n = 0;
    g_tache = tache;
    g_arret_demande = FALSE;
    g_dbg = tache == DEBOGUER ? D_COURT : D_ETEINT;
    g_dbg_doc = d;
    g_dbg_ligne = -1;
    memset(&g_saisie, 0, sizeof(g_saisie));
    panneau_montrer(O_RESULTAT);
    if (!processus_lancer(tache, chemin, suite)) {
        g_dbg = D_ETEINT;
        formater(g_etat_execution, 160, L"Lancement impossible");
        sortie_ecrire(L"Easy Language est introuvable à côté de l'éditeur. Réinstallez-le depuis le site.\n", -1);
        return;
    }
    g_depart = GetTickCount64();
    formater(g_etat_execution, 160, tache == CONSTRUIRE ? L"Création du .exe..." : L"En cours...");
    fermer_suggestions();
    g_foyer = F_SAISIE;
}

/* "Erreur ligne 3: ..." ou "Erreur ligne 3 de 'module.elg': ..." ; 0 sinon. */
static int ligne_erreur(const Texte *t, int l) {
    static const wchar_t DEBUT[] = L"Erreur ligne ";
    if (l < 0 || l >= t->nb || t->lignes[l].n < 14 || wmemcmp((wchar_t *)t->lignes[l].t, DEBUT, 13)) return 0;
    int n = 0;
    for (int i = 13; i < t->lignes[l].n && iswdigit(t->lignes[l].t[i]) && n < 10000000; i++) n = n * 10 + t->lignes[l].t[i] - '0';
    return n;
}

static void suivre_erreur(int l) {
    int n = ligne_erreur(&g_sortie, l);
    if (!n) return;
    wchar_t s[MAX_PATH + 1];
    int k = entre(g_sortie.lignes[l].n, 0, MAX_PATH);
    wmemcpy(s, (wchar_t *)g_sortie.lignes[l].t, (size_t)k);
    s[k] = 0;
    wchar_t *de = wcsstr(s, L" de '"), *points = wcschr(s, L':');
    if (de && points && de < points) { /* dans un module */
        de += 5;
        wchar_t *fin = wcschr(de, L'\'');
        if (fin) *fin = 0;
        for (wchar_t *p = de; *p; p++) if (*p == L'/') *p = L'\\';
        if (GetFileAttributesW(de) == INVALID_FILE_ATTRIBUTES || !doc_ouvrir(de, FALSE)) { avis(0, NULL, L"L'erreur est dans le module %s.", nom_de(de)); return; }
        aller(doc(), n - 1, -1);
        return;
    }
    if (g_dbg_doc) aller(g_dbg_doc, n - 1, -1);
}

static void termine(DWORD code) {
    processus_fini();
    double duree = (double)(GetTickCount64() - g_depart) / 1000;
    if (g_flux_n && g_dbg == D_COURT) sortie_ecrire(g_flux, (int)g_flux_n);
    g_flux_n = 0;
    BOOL debogage = g_dbg != D_ETEINT;
    g_dbg = D_ETEINT;
    g_dbg_ligne = -1;
    if (g_foyer == F_SAISIE) g_foyer = F_CODE;
    if (debogage) g_onglet_panneau = O_RESULTAT;
    if (g_arret_demande) formater(g_etat_execution, 160, L"Arrêté");
    else if (g_tache == CONSTRUIRE && !code) {
        formater(g_etat_execution, 160, L"Programme créé");
        avis(K_VOIR_EXE, L"Voir le fichier", L"%s est prêt. Il se lance sans installer Easy Language.", nom_de(g_exe));
        arbre_relire();
    } else if (!code) {
        int dixiemes = (int)(duree * 10 + 0.5);
        formater(g_etat_execution, 160, L"Terminé en %d,%d s", dixiemes / 10, dixiemes % 10);
    }
    else {
        int ligne = 0, l = g_sortie.nb - 1;
        while (l >= 0 && !(ligne = ligne_erreur(&g_sortie, l))) l--;
        if (ligne) {
            formater(g_etat_execution, 160, L"Erreur à la ligne %d", ligne);
            const Ligne *e = &g_sortie.lignes[l];
            int p = 0;
            while (p < e->n && e->t[p] != ':') p++;
            BOOL module = FALSE;
            for (int i = 0; i < p; i++) module |= e->t[i] == '\'';
            if (!module && g_dbg_doc && ligne <= g_dbg_doc->t.nb && p + 2 < e->n && faute_de(g_dbg_doc, ligne - 1) < 0) {
                wchar_t m[300];
                int n = entre(e->n - p - 2, 0, 299);
                wmemcpy(m, (wchar_t *)e->t + p + 2, (size_t)n);
                m[n] = 0;
                wchar_t correction[600] = L"";
                /* la ligne proposee suit "Essayez plutot :", sous la forme "    3 | ..." */
                for (int i = l + 1; i + 1 < g_sortie.nb; i++) {
                    if (g_sortie.lignes[i].n < 7 || wmemcmp((wchar_t *)g_sortie.lignes[i].t, L"Essayez", 7)) continue;
                    Ligne *c = &g_sortie.lignes[i + 1];
                    int b = 0;
                    while (b < c->n && c->t[b] != '|') b++;
                    if (b + 2 < c->n) { n = entre(c->n - b - 2, 0, 599); wmemcpy(correction, (wchar_t *)c->t + b + 2, (size_t)n); correction[n] = 0; }
                    break;
                }
                faute_ajouter(g_dbg_doc, ligne - 1, m, correction);
            }
        } else formater(g_etat_execution, 160, code < 256 ? L"Terminé avec une erreur (code %lu)" : L"Le programme a planté (code 0x%08lX)", (unsigned long)code);
    }
    redessiner();
}

static void repondre(void) {
    if (!processus_actif() || g_dbg == D_PAUSE) return;
    processus_repondre(g_saisie.t);
    sortie_ecrire(g_saisie.t, g_saisie.n);
    sortie_ecrire(L"\n", 1);
    memset(&g_saisie, 0, sizeof(g_saisie));
}

static void fautes_recevoir(unsigned numero, wchar_t *s) {
    g_verif_en_cours = FALSE;
    Doc *d = g_verif_doc;
    if (!d || d != doc()) { verifier_bientot(); free(s); return; }
    if (numero != d->t.version) { free(s); return; } /* une verification plus recente suivra */
    fautes_vider(d);
    for (wchar_t *p = s; *p;) {
        wchar_t *fin = p + wcscspn(p, L"\r\n"), *m = wcschr(p, L'\t'), *c = m ? wcschr(m + 1, L'\t') : NULL;
        wchar_t suite = *fin;
        *fin = 0;
        int l = _wtoi(p) - 1;
        if (m && m < fin) {
            *m = 0;
            if (c && c < fin) *c = 0; else c = NULL;
            faute_ajouter(d, entre(l, 0, d->t.nb - 1), m + 1, c ? c + 1 : NULL);
        }
        if (!suite) break;
        p = fin + 1;
        while (*p == L'\n' || *p == L'\r') p++;
    }
    free(s);
    redessiner();
}

static void verifier_maintenant(void) {
    KillTimer(g_fenetre, M_VERIFIER);
    Doc *d = doc();
    if (g_verif_en_cours) { verifier_bientot(); return; }
    if (!fini_par(d->nom, L".elg")) { if (d->nb_fautes) { fautes_vider(d); redessiner(); } return; }
    int n;
    u16 *s = texte_tout(&d->t, 0, &n);
    g_verif_doc = d;
    g_verif = d->t.version;
    g_verif_en_cours = TRUE;
    verifier_programme(s, n, g_verif);
    free(s);
}

/* ------------------------------------------------------------------ */
/* presse-papiers et champs de saisie                                 */

static void presse_ecrire(const wchar_t *s, int n) {
    if (!OpenClipboard(g_fenetre)) return;
    EmptyClipboard();
    int retours = 0;
    for (int i = 0; i < n; i++) retours += s[i] == L'\n';
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (size_t)(n + retours + 1) * sizeof(wchar_t));
    if (h) {
        wchar_t *d = GlobalLock(h);
        for (int i = 0; i < n; i++) { if (s[i] == L'\n') *d++ = L'\r'; *d++ = s[i]; }
        *d = 0;
        GlobalUnlock(h);
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
}
static wchar_t *presse_lire(void) {
    wchar_t *r = NULL;
    if (!OpenClipboard(g_fenetre)) return NULL;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *s = h ? GlobalLock(h) : NULL;
    if (s) { r = _wcsdup(s); GlobalUnlock(h); }
    CloseClipboard();
    return r;
}

static Champ *champ(void) {
    return g_foyer == F_SAISIE ? &g_saisie : g_foyer == F_RECHERCHE ? &g_cherche : g_foyer == F_REMPLACE ? &g_remplace : g_foyer == F_PALETTE ? &g_palette : NULL;
}
static void champ_mettre(Champ *c, const wchar_t *s, int n) {
    int a = c->curseur < c->ancre ? c->curseur : c->ancre, b = c->curseur < c->ancre ? c->ancre : c->curseur;
    n = entre(n, 0, 511 - (c->n - (b - a)));
    memmove(c->t + a + n, c->t + b, (size_t)(c->n - b + 1) * sizeof(wchar_t));
    if (n) memcpy(c->t + a, s, (size_t)n * sizeof(wchar_t));
    c->n += n - (b - a);
    c->curseur = c->ancre = a + n;
}
static void champ_donner(Champ *c, const wchar_t *s) {
    c->ancre = 0;
    c->curseur = c->n;
    champ_mettre(c, s, (int)wcslen(s));
}

static void palette_filtrer(void);
static void occurrence(int sens, BOOL sur_place);
static void champ_change(void) {
    if (g_foyer == F_PALETTE) palette_filtrer();
    if (g_foyer == F_RECHERCHE) occurrence(1, TRUE);
    redessiner();
}

static BOOL champ_touche(Champ *c, int vk, BOOL ctrl, BOOL maj) {
    int p = c->curseur;
    switch (vk) {
        case VK_LEFT: if (p) p--; if (ctrl) while (p && c->t[p - 1] != L' ') p--; break;
        case VK_RIGHT: if (p < c->n) p++; if (ctrl) while (p < c->n && c->t[p] != L' ') p++; break;
        case VK_HOME: p = 0; break;
        case VK_END: p = c->n; break;
        case VK_BACK: case VK_DELETE:
            if (c->curseur == c->ancre) {
                if (vk == VK_BACK) { if (c->ancre) c->ancre--; if (ctrl) while (c->ancre && c->t[c->ancre - 1] != L' ') c->ancre--; }
                else if (c->ancre < c->n) c->ancre++;
            }
            champ_mettre(c, NULL, 0);
            champ_change();
            return TRUE;
        default: return FALSE;
    }
    c->curseur = p;
    if (!maj) c->ancre = p;
    redessiner();
    return TRUE;
}

static void copier(BOOL couper) {
    Champ *c = champ();
    if (c && c->curseur != c->ancre) {
        int a = c->curseur < c->ancre ? c->curseur : c->ancre, b = c->curseur + c->ancre - a;
        presse_ecrire(c->t + a, b - a);
        if (couper) { champ_mettre(c, NULL, 0); champ_change(); }
        return;
    }
    if (c && !(g_foyer == F_SAISIE && texte_a_selection(&g_sortie))) return;
    BOOL code = g_foyer == F_CODE;
    Texte *t = code ? &doc()->t : &g_sortie;
    Pos a, b;
    texte_bornes(t, &a, &b);
    BOOL ligne = !texte_a_selection(t);
    if (ligne) { a = (Pos){t->curseur.l, 0}; b = (Pos){t->curseur.l, t->lignes[t->curseur.l].n}; }
    int n;
    u16 *s = texte_extraire(t, a, b, &n);
    if (n) presse_ecrire(s, n);
    free(s);
    if (couper && code) {
        if (ligne) MODIFIER(texte_supprimer_lignes(&d->t));
        else MODIFIER(texte_effacer(&d->t, 0, 0));
    }
}
static void coller(void) {
    wchar_t *s = presse_lire();
    if (!s) return;
    Champ *c = champ();
    if (g_foyer == F_SORTIE && processus_actif()) { g_foyer = F_SAISIE; c = &g_saisie; }
    if (c) { champ_mettre(c, s, (int)wcscspn(s, L"\r\n")); champ_change(); }
    else if (g_foyer == F_CODE) { fermer_suggestions(); MODIFIER(texte_coller(&d->t, s, (int)wcslen(s))); }
    free(s);
}

/* ------------------------------------------------------------------ */
/* recherche                                                          */

static void occurrence(int sens, BOOL sur_place) {
    Doc *d = doc();
    if (!g_cherche.n) return;
    Pos a, b, de, fin;
    texte_bornes(&d->t, &de, &fin);
    if (texte_chercher(&d->t, g_cherche.t, g_cherche.n, sens < 0 || sur_place ? de : fin, sens, g_casse, &a, &b)) {
        texte_placer(&d->t, a, 0);
        texte_placer(&d->t, b, 1);
        montrer_curseur(TRUE);
    }
    redessiner();
}
static BOOL occurrence_ici(const Ligne *l, int c) {
    if (c + g_cherche.n > l->n) return FALSE;
    for (int i = 0; i < g_cherche.n; i++) {
        wchar_t x = l->t[c + i], y = g_cherche.t[i];
        if (x != y && (g_casse || towlower(x) != towlower(y))) return FALSE;
    }
    return TRUE;
}
/* Nombre de resultats et rang de celui qui est choisi. */
static void occurrences(int *total, int *rang) {
    static int garde_total, garde_n;
    static unsigned version;
    static const Doc *quel;
    static wchar_t motif[512];
    static BOOL casse;
    Doc *d = doc();
    Pos a, b;
    texte_bornes(&d->t, &a, &b);
    BOOL neuf = quel != d || version != d->t.version || casse != g_casse || wcscmp(motif, g_cherche.t);
    if (neuf) garde_total = 0;
    garde_n = 0;
    for (int l = 0; l < d->t.nb && g_cherche.n; l++) {
        if (!neuf && l > a.l) break;
        for (int c = 0; c + g_cherche.n <= d->t.lignes[l].n; c++) {
            if (!occurrence_ici(&d->t.lignes[l], c)) continue;
            if (neuf) garde_total++;
            if (l < a.l || (l == a.l && c <= a.c)) garde_n++;
            c += g_cherche.n - 1;
        }
    }
    quel = d;
    version = d->t.version;
    casse = g_casse;
    wcscpy(motif, g_cherche.t);
    *total = garde_total;
    *rang = b.l == a.l && b.c - a.c == g_cherche.n && occurrence_ici(&d->t.lignes[a.l], a.c) ? garde_n : 0;
}
static void remplacer_un(void) {
    Doc *d = doc();
    Pos a, b;
    texte_bornes(&d->t, &a, &b);
    if (a.l == b.l && g_cherche.n && b.c - a.c == g_cherche.n && occurrence_ici(&d->t.lignes[a.l], a.c))
        MODIFIER(texte_remplacer(&d->t, a, b, g_remplace.t, g_remplace.n));
    occurrence(1, FALSE);
}
static void ouvrir_recherche(BOOL remplacer) {
    Doc *d = doc();
    Pos a, b;
    texte_bornes(&d->t, &a, &b);
    if (g_foyer == F_CODE && a.l == b.l && b.c > a.c && b.c - a.c < 200) {
        wchar_t s[201];
        wmemcpy(s, (wchar_t *)d->t.lignes[a.l].t + a.c, (size_t)(b.c - a.c));
        s[b.c - a.c] = 0;
        champ_donner(&g_cherche, s);
    }
    g_recherche = TRUE;
    g_avec_remplace = remplacer;
    g_foyer = F_RECHERCHE;
    g_cherche.ancre = 0;
    g_cherche.curseur = g_cherche.n;
    fermer_suggestions();
    redessiner();
}

/* ------------------------------------------------------------------ */
/* palette                                                            */

static wchar_t plat(wchar_t c) {
    c = (wchar_t)towlower(c);
    if (wcschr(L"àâä", c) && c) return L'a';
    if (wcschr(L"éèêë", c) && c) return L'e';
    if (wcschr(L"îï", c) && c) return L'i';
    if (wcschr(L"ôö", c) && c) return L'o';
    if (wcschr(L"ùûü", c) && c) return L'u';
    return c == L'ç' ? L'c' : c;
}
/* Tous les mots demandes, dans n'importe quel ordre ; 0 si l'un manque. */
static int correspond(const wchar_t *nom, const wchar_t *demande) {
    int note = 1;
    while (*demande) {
        while (*demande == L' ') demande++;
        int k = (int)wcscspn(demande, L" "), trouve = 0;
        for (const wchar_t *p = nom; k && *p && !trouve; p++) {
            int i = 0;
            while (i < k && p[i] && plat(p[i]) == plat(demande[i])) i++;
            if (i == k) trouve = p == nom ? 3 : p[-1] == L' ' || p[-1] == L'_' ? 2 : 1;
        }
        if (k && !trouve) return 0;
        note += trouve;
        demande += k;
    }
    return note;
}
static void choix_ajouter(const wchar_t *nom, const wchar_t *detail, int genre, int valeur, const wchar_t *demande) {
    int note = correspond(nom, demande);
    if (!note || g_nb_choix == CHOIX_MAX) return;
    for (int i = 0; i < g_nb_choix && genre == G_FICHIER; i++) if (!_wcsicmp(g_choix[i].detail, detail)) return;
    int i = g_nb_choix++;
    while (i > 0 && g_choix[i - 1].note < note) { g_choix[i] = g_choix[i - 1]; i--; }
    Choix *c = &g_choix[i];
    formater(c->nom, MAX_PATH, L"%s", nom);
    formater(c->detail, MAX_PATH, L"%s", detail);
    c->genre = genre;
    c->valeur = valeur;
    c->note = note;
}
static void exemples_ajouter(const wchar_t *dossier, const wchar_t *demande, int niveau) {
    wchar_t motif[MAX_PATH], chemin[MAX_PATH], nom[MAX_PATH];
    if (wcslen(dossier) > MAX_PATH - 80) return;
    formater(motif, MAX_PATH, L"%s\\*", dossier);
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(motif, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (cache(&d)) continue;
        formater(chemin, MAX_PATH, L"%s\\%s", dossier, d.cFileName);
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (niveau < 2) exemples_ajouter(chemin, demande, niveau + 1); continue; }
        if (!fini_par(d.cFileName, L".elg")) continue;
        formater(nom, MAX_PATH, niveau ? L"%s : %.*s" : L"%.0s%.*s", nom_de(dossier), (int)wcslen(d.cFileName) - 4, d.cFileName);
        choix_ajouter(nom, chemin, G_EXEMPLE, 0, demande);
    } while (FindNextFileW(h, &d));
    FindClose(h);
}

/* Le premier signe choisit la liste : > commandes, : ligne, @ fonctions, ! exemples. */
static void palette_filtrer(void) {
    const wchar_t *s = g_palette.t, *reste = s + (*s && wcschr(L">:@!", *s) ? 1 : 0);
    Doc *d = doc();
    g_nb_choix = g_palette_choix = g_palette_y = 0;
    if (*s == L'>') {
        for (int i = 0; i < NB_COMMANDES; i++)
            if (COMMANDES[i].id && COMMANDES[i].menu > -2 && COMMANDES[i].id != K_RECENTS && COMMANDES[i].id != K_PALETTE && possible(COMMANDES[i].id))
                choix_ajouter(COMMANDES[i].nom, COMMANDES[i].raccourci, G_COMMANDE, COMMANDES[i].id, reste);
    } else if (*s == L':') {
        int l = _wtoi(reste);
        wchar_t nom[80];
        if (l > 0) {
            formater(nom, 80, L"Aller à la ligne %d", entre(l, 1, d->t.nb));
            choix_ajouter(nom, L"", G_LIGNE, entre(l, 1, d->t.nb) - 1, L"");
        }
    } else if (*s == L'@') {
        static Repere r[CHOIX_MAX];
        int n = texte_plan(&d->t, r, CHOIX_MAX);
        for (int i = 0; i < n; i++) {
            wchar_t *nom = en_large(r[i].nom, -1), detail[32];
            formater(detail, 32, L"ligne %d", r[i].ligne + 1);
            choix_ajouter(nom, detail, G_REPERE, r[i].ligne, reste);
            free(nom);
        }
    } else if (*s == L'!') {
        wchar_t dossier[MAX_PATH];
        chemin_voisin(L"exemples", dossier);
        exemples_ajouter(dossier, reste, 0);
    } else {
        for (int i = 0; i < g_nb_docs; i++) if (g_docs[i]->chemin[0]) choix_ajouter(g_docs[i]->nom, g_docs[i]->chemin, G_FICHIER, 0, reste);
        for (int i = 0; i < g_nb_recents; i++) choix_ajouter(nom_de(g_recents[i]), g_recents[i], G_FICHIER, 0, reste);
        for (int i = 0; i < g_nb_arbre; i++) if (!g_arbre[i].dossier) choix_ajouter(nom_de(g_arbre[i].chemin), g_arbre[i].chemin, G_FICHIER, 0, reste);
    }
}
static void palette_ouvrir(const wchar_t *debut) {
    champ_donner(&g_palette, debut);
    g_palette_ouverte = TRUE;
    g_recherche = FALSE;
    g_foyer = F_PALETTE;
    fermer_suggestions();
    palette_filtrer();
    redessiner();
}
static void palette_fermer(void) { g_palette_ouverte = FALSE; g_foyer = F_CODE; redessiner(); }
static void palette_valider(int i) {
    if (i < 0 || i >= g_nb_choix) return;
    Choix c = g_choix[i];
    palette_fermer();
    switch (c.genre) {
        case G_COMMANDE: executer(c.valeur, 0); break;
        case G_FICHIER: doc_ouvrir(c.detail, FALSE); break;
        case G_EXEMPLE: doc_ouvrir(c.detail, TRUE); break;
        default: aller(doc(), c.valeur, -1);
    }
}

/* ------------------------------------------------------------------ */
/* dessin : elements communs                                          */

static void zone(RECT r, int commande, int valeur, const wchar_t *bulle) {
    if (g_nb_zones < 1024) g_zones[g_nb_zones++] = (Zone){r, commande, valeur, bulle};
}
static BOOL chaude(int commande, int valeur) { return g_chaude_c == commande && g_chaude_v == valeur; }

static void icone(int x, int y, int cote, wchar_t signe, Couleur c, int police) {
    ecrire_dans(police, rc(x, y, cote, cote), (wchar_t[]){signe, 0}, c, A_CENTRE);
}

enum { B_PLAT, B_PRINCIPAL, B_CADRE };
/* Dessine un bouton et renvoie sa largeur ; aligne a droite si x < 0 (-x : bord droit). */
static int bouton(int x, int y, int h, int commande, int valeur, wchar_t signe, const wchar_t *texte, int style, const wchar_t *bulle) {
    BOOL actif = possible(commande), survol = actif && chaude(commande, valeur);
    int l = texte ? dp(12) * 2 + largeur(P_UI, texte, -1) + (signe ? dp(22) : 0) : h;
    if (x < 0) x = -x - l;
    RECT r = rc(x, y, l, h);
    Couleur c = !actif ? g_theme[T_DISCRET] : style == B_PRINCIPAL ? g_theme[T_SUR_ACCENT] : g_theme[T_TEXTE];
    if (style == B_PRINCIPAL && actif) { arrondi(r, dp(6), g_theme[T_ACCENT]); if (survol) voiler((RECT){r.left + dp(4), r.top, r.right - dp(4), r.bottom}, 0xFFFFFF, 26); }
    else if (style != B_PLAT) cadre(r, dp(6), g_theme[T_TRAIT], survol ? g_theme[T_SURVOL] : g_theme[T_BARRE]);
    else if (survol) arrondi(r, dp(5), g_theme[T_SURVOL]);
    int tx = x + dp(12);
    if (signe) { icone(texte ? tx - dp(3) : x, texte ? y + (h - dp(20)) / 2 : y, texte ? dp(20) : h, signe, c, texte ? P_ICONE : P_ICONE_PETITE); if (texte) tx += dp(22); }
    if (texte) ecrire_dans(style == B_PRINCIPAL ? P_UI_GRAS : P_UI, (RECT){tx, y, r.right - dp(4), r.bottom}, texte, c, A_GAUCHE);
    if (actif) zone(r, commande, valeur, bulle);
    return l;
}

static void defil(RECT piste, int *y, int total, int vue, BOOL plat) {
    *y = entre(*y, 0, total - vue > 0 ? total - vue : 0);
    if (total <= vue || g_nb_defils == 12) return;
    int i = g_nb_defils++;
    g_defils[i] = (Defil){y, total, vue, piste, plat};
    int long_ = plat ? piste.right - piste.left : piste.bottom - piste.top;
    int taille = entre(MulDiv(long_, vue, total), dp(28), long_), ou = MulDiv(long_ - taille, *y, total - vue);
    RECT r = plat ? rc(piste.left + ou, piste.top, taille, piste.bottom - piste.top) : rc(piste.left, piste.top + ou, piste.right - piste.left, taille);
    InflateRect(&r, plat ? 0 : -dp(3), plat ? -dp(3) : 0);
    BOOL tenu = g_tire.quoi == T_DEFIL && g_tire.indice == i;
    arrondi(r, dp(3), g_theme[tenu || chaude(K_DEFIL, i) ? T_DISCRET : T_TRAIT]);
    zone(piste, K_DEFIL, i, NULL);
}

static void champ_dessiner(RECT r, Champ *c, Foyer f, const wchar_t *vide, int police) {
    BOOL ici = g_foyer == f;
    cadre(r, dp(5), g_theme[ici ? T_VIOLET : T_TRAIT], g_theme[T_FOND]);
    zone(r, K_CHAMP, f, NULL);
    RECT d = r;
    InflateRect(&d, -dp(9), -dp(2));
    int large = d.right - d.left, cx = largeur(police, c->t, c->curseur);
    if (cx - c->x > large - dp(2)) c->x = cx - large + dp(2);
    if (cx < c->x) c->x = cx;
    int h = hauteur(police), y = (r.top + r.bottom - h) / 2;
    dessin_couper(&d);
    if (!c->n) ecrire(police, d.left, y, vide, -1, g_theme[T_DISCRET]);
    if (c->curseur != c->ancre) {
        int ax = largeur(police, c->t, c->ancre);
        remplir((RECT){d.left - c->x + (ax < cx ? ax : cx), y, d.left - c->x + (ax < cx ? cx : ax), y + h}, g_theme[T_SELECTION]);
    }
    ecrire(police, d.left - c->x, y, c->t, c->n, g_theme[T_TEXTE]);
    dessin_couper(NULL);
    if (ici) { g_caret = (POINT){d.left - c->x + cx, y}; g_caret_h = h; }
}

/* ------------------------------------------------------------------ */
/* dessin : barre, cote, onglets                                      */

static void dessiner_barre(void) {
    RECT r = g_r.barre;
    remplir(r, g_theme[T_BARRE]);
    int x = r.left + dp(8), h = dp(30), y = r.top + (r.bottom - r.top - h) / 2;
    for (int i = 0; i < NB_MENUS; i++) {
        int l = largeur(P_UI, MENUS[i], -1) + dp(20);
        RECT b = rc(x, y, l, h);
        if (chaude(K_MENU, i)) arrondi(b, dp(5), g_theme[T_SURVOL]);
        ecrire_dans(P_UI, b, MENUS[i], g_theme[T_TEXTE], A_CENTRE);
        zone(b, K_MENU, i, NULL);
        x += l;
    }
    int d = r.right - dp(10);
    if (processus_actif()) {
        d -= bouton(-d, y, h, K_ARRETER, 0, 0xE71A, L"Arrêter", g_dbg ? B_CADRE : B_PRINCIPAL, L"Maj+F5") + dp(8);
        if (g_dbg) {
            d -= bouton(-d, y, h, K_CONTINUER, 0, 0xE768, L"Continuer", B_CADRE, L"Jusqu'au prochain point d'arrêt (F7)") + dp(8);
            bouton(-d, y, h, K_PAS, 0, 0xE76C, L"Ligne suivante", B_PRINCIPAL, L"F10");
        }
        return;
    }
    d -= bouton(-d, y, h, K_LANCER, 0, 0xE768, L"Lancer", B_PRINCIPAL, L"F5") + dp(8);
    d -= bouton(-d, y, h, K_DEBOGUER, 0, 0xEBE8, L"Déboguer", B_CADRE, L"Avancer ligne par ligne (F6)") + dp(8);
    if (d - x > dp(150)) bouton(-d, y, h, K_CONSTRUIRE, 0, 0xE7B8, L"Créer un .exe", B_CADRE, L"Un programme à donner à n'importe qui (Ctrl+Maj+B)");
}

static void dessiner_cote(void) {
    RECT r = g_r.cote;
    if (r.right <= r.left) return;
    remplir(r, g_theme[T_PANNEAU]);
    int h = dp(26), y = r.top + dp(6), l = r.right - r.left;
    const wchar_t *titre_ = g_dossier[0] ? nom_de(g_dossier) : L"Fichiers";
    ecrire_dans(P_UI_GRAS, (RECT){r.left + dp(14), y, r.right - dp(64), y + h}, *titre_ ? titre_ : g_dossier, g_theme[T_TEXTE], A_GAUCHE);
    int bx = r.right - dp(8);
    bx -= bouton(-bx, y, h, K_DOSSIER, 0, 0xE838, NULL, B_PLAT, L"Ouvrir un autre dossier");
    if (g_dossier[0] && wcschr(g_dossier, L'\\')) bouton(-bx, y, h, K_REMONTER, 0, 0xE74A, NULL, B_PLAT, L"Dossier parent");
    y += h + dp(4);

    static Repere plan[200];
    int nb_plan = texte_plan(&doc()->t, plan, 200);
    int h_plan = nb_plan ? (nb_plan + 1) * h + dp(12) : 0, max_plan = (r.bottom - y) * 2 / 5;
    if (h_plan > max_plan) h_plan = max_plan;
    RECT liste = {r.left, y, r.right, r.bottom - h_plan};
    int total = g_nb_arbre * h;
    dessin_couper(&liste);
    int debut_defil = g_nb_defils;
    g_cote_y = entre(g_cote_y, 0, total > liste.bottom - liste.top ? total - (liste.bottom - liste.top) : 0);
    for (int i = g_cote_y / h; i < g_nb_arbre; i++) {
        int ly = liste.top + i * h - g_cote_y;
        if (ly >= liste.bottom) break;
        Entree *e = &g_arbre[i];
        RECT b = rc(r.left + dp(6), ly, l - dp(12), h);
        BOOL actif = !_wcsicmp(e->chemin, doc()->chemin);
        if (actif || chaude(K_ENTREE, i)) arrondi(b, dp(5), g_theme[actif ? T_LIGNE : T_SURVOL]);
        int x = b.left + dp(6) + e->niveau * dp(14);
        if (e->dossier) icone(x, ly, h, e->ouvert ? 0xE70D : 0xE76C, g_theme[T_DISCRET], P_ICONE_PETITE);
        else icone(x, ly, h, 0xE8A5, g_theme[fini_par(e->chemin, L".elg") ? T_ACCENT : T_DISCRET], P_ICONE_PETITE);
        ecrire_dans(P_UI, (RECT){x + h, ly, b.right - dp(6), ly + h}, nom_de(e->chemin), g_theme[T_TEXTE], A_GAUCHE);
        IntersectRect(&b, &b, &liste);
        zone(b, K_ENTREE, i, NULL);
    }
    (void)debut_defil;
    defil((RECT){r.right - dp(10), liste.top, r.right, liste.bottom}, &g_cote_y, total, liste.bottom - liste.top, FALSE);
    dessin_couper(&r);
    if (!g_nb_arbre) paragraphe(P_UI, (RECT){r.left + dp(14), y + dp(4), r.right - dp(14), liste.bottom}, L"Enregistrez votre programme ou ouvrez un dossier : ses fichiers seront ici.", g_theme[T_DISCRET], FALSE);
    if (nb_plan) {
        y = r.bottom - h_plan;
        remplir(rc(r.left, y, l, dp(1)), g_theme[T_TRAIT]);
        ecrire_dans(P_UI_GRAS, rc(r.left + dp(14), y + dp(6), l, h), L"Dans ce programme", g_theme[T_TEXTE], A_GAUCHE);
        y += dp(6) + h;
        for (int i = 0; i < nb_plan && y + h <= r.bottom; i++, y += h) {
            RECT b = rc(r.left + dp(6), y, l - dp(12), h);
            if (chaude(K_REPERE, plan[i].ligne)) arrondi(b, dp(5), g_theme[T_SURVOL]);
            wchar_t *nom = en_large(plan[i].nom, -1);
            int x = b.left + dp(8) + (plan[i].niveau ? dp(14) : 0);
            arrondi(rc(x, y + h / 2 - dp(3), dp(6), dp(6)), dp(3), g_theme[T_SYNTAXE + (plan[i].classe ? C_MODULE : C_FONCTION)]);
            ecrire_dans(P_UI, (RECT){x + dp(14), y, b.right - dp(6), y + h}, nom, g_theme[T_TEXTE], A_GAUCHE);
            free(nom);
            zone(b, K_REPERE, plan[i].ligne, NULL);
        }
    }
    dessin_couper(NULL);
    zone((RECT){r.right - dp(3), r.top, r.right + dp(3), r.bottom}, K_BORD_COTE, 0, NULL);
}

static void dessiner_onglets(void) {
    RECT r = g_r.onglets;
    remplir(r, g_theme[T_BARRE]);
    int h = r.bottom - r.top, dispo = r.right - r.left - h, larges[DOCS_MAX], total = 0;
    for (int i = 0; i < g_nb_docs; i++) total += larges[i] = entre(largeur(P_UI, g_docs[i]->nom, -1) + dp(58), dp(110), dp(240));
    int x = r.left;
    for (int i = 0; i < g_nb_docs; i++) {
        int l = total > dispo ? dispo / g_nb_docs : larges[i];
        RECT b = rc(x, r.top, l, h);
        BOOL actif = i == g_actif_doc, survol = chaude(K_ONGLET, i) || chaude(K_FERMER_ONGLET, i);
        if (actif) { remplir(b, g_theme[T_FOND]); remplir(rc(x, r.top, l, dp(2)), g_theme[T_ACCENT]); }
        else if (survol) remplir(b, g_theme[T_SURVOL]);
        zone(b, K_ONGLET, i, g_docs[i]->chemin[0] ? g_docs[i]->chemin : NULL);
        ecrire_dans(P_UI, (RECT){x + dp(14), r.top, b.right - dp(32), r.bottom}, g_docs[i]->nom, g_theme[actif ? T_TEXTE : T_DISCRET], A_GAUCHE);
        RECT f = rc(b.right - dp(28), r.top + (h - dp(20)) / 2, dp(20), dp(20));
        if (chaude(K_FERMER_ONGLET, i)) arrondi(f, dp(4), g_theme[T_TRAIT]);
        if (texte_modifie(&g_docs[i]->t) && !survol) arrondi(rc(f.left + dp(6), f.top + dp(6), dp(8), dp(8)), dp(4), g_theme[T_ACCENT]);
        else if (actif || survol) icone(f.left, f.top, dp(20), 0xE8BB, g_theme[T_DISCRET], P_ICONE_PETITE);
        zone(f, K_FERMER_ONGLET, i, L"Fermer (Ctrl+W)");
        x += l;
    }
    bouton(x + dp(4), r.top + dp(4), h - dp(8), K_NOUVEAU, 0, 0xE710, NULL, B_PLAT, L"Nouveau programme (Ctrl+N)");
}

/* ------------------------------------------------------------------ */
/* dessin : code                                                      */

static void dessiner_accueil(int x, int y) {
    ecrire(P_TITRE, x, y, L"Écrivez votre premier programme", -1, g_theme[T_TEXTE]);
    y += hauteur(P_TITRE) + dp(6);
    ecrire(P_UI, x, y, L"Tapez directement ici, ou partez de l'un de ces points :", -1, g_theme[T_DISCRET]);
    y += dp(34);
    const struct { int commande; wchar_t signe; const wchar_t *nom, *touche; } L[] = {
        {K_EXEMPLE, 0xE8F1, L"Ouvrir un exemple", L""}, {K_OUVRIR, 0xE8E5, L"Ouvrir un fichier", L"Ctrl+O"},
        {K_PALETTE, 0xE721, L"Chercher une commande", L"Ctrl+Maj+P"}, {K_GUIDE, 0xE897, L"Lire la documentation", L"F1"},
    };
    for (int i = 0; i < 4; i++, y += dp(34)) {
        RECT b = rc(x - dp(8), y, dp(330), dp(32));
        if (chaude(L[i].commande, 100)) arrondi(b, dp(6), g_theme[T_SURVOL]);
        icone(x, y, dp(32), L[i].signe, g_theme[T_ACCENT], P_ICONE);
        ecrire_dans(P_UI, (RECT){x + dp(40), y, b.right, b.bottom}, L[i].nom, g_theme[T_TEXTE], A_GAUCHE);
        ecrire_dans(P_UI, (RECT){x, y, b.right - dp(12), b.bottom}, L[i].touche, g_theme[T_DISCRET], A_DROITE);
        zone(b, L[i].commande, 100, NULL);
    }
    if (!g_nb_recents) return;
    y += dp(18);
    ecrire(P_UI_GRAS, x, y, L"Récents", -1, g_theme[T_TEXTE]);
    y += dp(24);
    for (int i = 0; i < g_nb_recents && i < 5 && y < g_r.code.bottom - dp(28); i++, y += dp(28)) {
        RECT b = rc(x - dp(8), y, dp(520), dp(28));
        if (chaude(K_RECENT, i)) arrondi(b, dp(6), g_theme[T_SURVOL]);
        const wchar_t *nom = nom_de(g_recents[i]);
        ecrire_dans(P_UI, (RECT){x, y, b.right, b.bottom}, nom, g_theme[T_VIOLET], A_GAUCHE);
        wchar_t dossier[MAX_PATH];
        dossier_de(g_recents[i], dossier);
        ecrire_dans(P_PETIT, (RECT){x + largeur(P_UI, nom, -1) + dp(12), y, b.right - dp(8), b.bottom}, dossier, g_theme[T_DISCRET], A_GAUCHE);
        zone(b, K_RECENT, i, NULL);
    }
}

static void surligner(int x, int y, int de, int a, Couleur c) { remplir(rc(x + de * g_car, y, (a - de) * g_car, g_ligne), c); }

static void dessiner_ligne(Doc *d, int l, int x0, int y, int premier, int dernier) {
    Ligne *li = &d->t.lignes[l];
    int de = premier < li->n ? premier : li->n, a = dernier < li->n ? dernier : li->n;
    if (a <= de) return;
    uint8_t *classes = allouer((size_t)li->n);
    texte_colorer(li->t, li->n, classes);
    for (int i = de; i < a;) {
        int j = i;
        while (j < a && classes[j] == classes[i]) j++;
        ecrire_code(x0 + i * g_car, y + g_monte, li->t + i, j - i, g_theme[T_SYNTAXE + classes[i]], FALSE);
        i = j;
    }
    free(classes);
}

static void dessiner_code(void) {
    RECT r = g_r.code;
    Doc *d = doc();
    Texte *t = &d->t;
    remplir(r, g_theme[T_FOND]);
    int h = r.bottom - r.top, g = gouttiere(d), l = r.right - r.left - g;
    int total = t->nb * g_ligne + (h > g_ligne * 4 ? h - g_ligne * 4 : 0);
    if (t->nb * g_ligne <= h) total = h;
    d->y = entre(d->y, 0, total - h);
    int plus_long = 0, premiere_l = d->y / g_ligne, derniere_l = (d->y + h) / g_ligne;
    if (derniere_l >= t->nb) derniere_l = t->nb - 1;
    for (int i = premiere_l; i <= derniere_l; i++) if (t->lignes[i].n > plus_long) plus_long = t->lignes[i].n;
    int total_x = (plus_long + 8) * g_car;
    if (total_x < d->x + l && d->x) total_x = d->x + l;
    int x0 = r.left + g - d->x, col0 = d->x / g_car, col1 = (d->x + l) / g_car + 2;
    Pos sa, sb, pa, pb;
    texte_bornes(t, &sa, &sb);
    BOOL choisi = texte_a_selection(t), paire = !choisi && texte_paire(t, t->curseur, &pa, &pb);
    RECT zone_texte = {r.left + g, r.top, r.right, r.bottom};

    zone(r, K_BLOC, T_CODE, NULL);
    zone((RECT){r.left, r.top, r.left + g, r.bottom}, K_GOUTTIERE, 0, NULL);
    if (vierge(d)) {
        dessiner_accueil(r.left + g + dp(30), r.top + entre(h / 8, dp(40), dp(110)));
    }

    /* mot choisi : ses autres apparitions */
    int nb_mot = choisi && sa.l == sb.l ? sb.c - sa.c : 0;
    for (int i = 0; i < nb_mot; i++) if (!iswalnum(t->lignes[sa.l].t[sa.c + i]) && t->lignes[sa.l].t[sa.c + i] != '_') nb_mot = 0;

    for (int i = premiere_l; i <= derniere_l; i++) {
        int y = r.top + i * g_ligne - d->y;
        Ligne *li = &t->lignes[i];
        BOOL courante = i == t->curseur.l, pause = d == g_dbg_doc && i == g_dbg_ligne;
        dessin_couper(&r);
        if (pause) remplir((RECT){r.left, y, r.right, y + g_ligne}, g_theme[T_PAUSE]);
        else if (courante && !choisi && !vierge(d)) remplir((RECT){r.left, y, r.right, y + g_ligne}, g_theme[T_LIGNE]);
        int f = faute_de(d, i);

        /* gouttiere */
        int cy = y + g_ligne / 2;
        if (parmi(d->points, d->nb_points, i)) arrondi(rc(r.left + dp(9), cy - dp(5), dp(11), dp(11)), dp(6), g_theme[T_ERREUR]);
        else if (chaude(K_GOUTTIERE, 0) && g_souris.y >= y && g_souris.y < y + g_ligne && g_souris.x < r.left + dp(24))
            cadre(rc(r.left + dp(9), cy - dp(5), dp(11), dp(11)), dp(6), g_theme[T_DISCRET], g_theme[T_FOND]);
        if (pause) icone(r.left + dp(5), cy - dp(10), dp(20), 0xE76C, g_theme[T_ACCENT], P_ICONE_PETITE);
        wchar_t numero[16];
        int n = _snwprintf(numero, 16, L"%d", i + 1);
        ecrire_code(r.left + g - dp(18) - n * g_car, y + g_monte, numero, n, g_theme[f >= 0 ? T_ERREUR : courante ? T_TEXTE : T_DISCRET], FALSE);

        dessin_couper(&zone_texte);
        /* reperes de retrait */
        int retrait = 0;
        for (int k = i; k < t->nb && k < i + 20; k++) {
            retrait = 0;
            while (retrait < t->lignes[k].n && t->lignes[k].t[retrait] == ' ') retrait++;
            if (retrait < t->lignes[k].n) break;
            retrait = 0;
        }
        for (int c = 4; c < retrait; c += 4) remplir(rc(x0 + c * g_car, y, 1, g_ligne), g_theme[T_TRAIT]);

        if (g_recherche && g_cherche.n)
            for (int c = 0; c + g_cherche.n <= li->n; c++)
                if (occurrence_ici(li, c)) { surligner(x0, y, c, c + g_cherche.n, g_theme[T_TROUVE]); c += g_cherche.n - 1; }
        if (nb_mot > 1 && !g_recherche)
            for (int c = 0; c + nb_mot <= li->n; c++) {
                if (memcmp(li->t + c, t->lignes[sa.l].t + sa.c, (size_t)nb_mot * 2)) continue;
                if ((c && (iswalnum(li->t[c - 1]) || li->t[c - 1] == '_')) || (c + nb_mot < li->n && (iswalnum(li->t[c + nb_mot]) || li->t[c + nb_mot] == '_'))) continue;
                surligner(x0, y, c, c + nb_mot, g_theme[T_SURVOL]);
            }
        if (choisi && i >= sa.l && i <= sb.l) surligner(x0, y, i == sa.l ? sa.c : 0, i == sb.l ? sb.c : li->n + 1, g_theme[T_SELECTION]);
        if (paire) {
            if (pa.l == i) cadre(rc(x0 + pa.c * g_car - 1, y + dp(1), g_car + 2, g_ligne - dp(2)), dp(3), g_theme[T_DISCRET], g_theme[T_LIGNE]);
            if (pb.l == i) cadre(rc(x0 + pb.c * g_car - 1, y + dp(1), g_car + 2, g_ligne - dp(2)), dp(3), g_theme[T_DISCRET], g_theme[T_LIGNE]);
        }
        dessiner_ligne(d, i, x0, y, col0, col1);
        if (f >= 0) {
            int de, a;
            etendue(d, &d->fautes[f], &de, &a);
            vague(x0 + de * g_car, y + g_ligne - dp(5), (a - de) * g_car, g_theme[T_ERREUR]);
            /* le message, au bout de la ligne */
            int mx = x0 + (li->n + 4) * g_car;
            if (mx < r.right - dp(120)) ecrire_dans(P_PETIT, (RECT){mx, y, r.right - dp(18), y + g_ligne}, d->fautes[f].message, g_theme[T_ERREUR], A_GAUCHE);
        }
    }
    dessin_couper(NULL);
    if (d->x) voiler(rc(r.left + g, r.top, dp(4), h), 0, 40);

    RECT piste = {r.right - dp(12), r.top, r.right, r.bottom};
    defil(piste, &d->y, total, h, FALSE);
    for (int i = 0; i < d->nb_fautes; i++) remplir(rc(piste.left + dp(2), r.top + MulDiv(d->fautes[i].ligne * g_ligne, h, total), dp(8), dp(3)), g_theme[T_ERREUR]);
    if (total_x > l) defil((RECT){r.left + g, r.bottom - dp(12), r.right - dp(12), r.bottom}, &d->x, total_x, l, TRUE);
    else d->x = 0;

    if (g_foyer == F_CODE) {
        int cx = x0 + t->curseur.c * g_car, cy = r.top + t->curseur.l * g_ligne - d->y;
        if (cx >= r.left + g - 1 && cx < r.right && cy + g_ligne > r.top && cy < r.bottom) {
            g_caret = (POINT){cx, cy + g_monte};
            g_caret_h = g_ligne - 2 * g_monte;
        }
    }
}

/* ------------------------------------------------------------------ */
/* dessin : panneau du bas et barre d'etat                            */

static void dessiner_sortie(RECT r) {
    RECT z = r;
    BOOL question = processus_actif() && g_dbg != D_PAUSE && g_dbg != D_INVITE && g_tache != CONSTRUIRE;
    if (question) {
        z.bottom -= dp(44);
        champ_dessiner((RECT){r.left + dp(12), z.bottom + dp(4), r.right - dp(16), r.bottom - dp(8)}, &g_saisie, F_SAISIE, L"Si le programme pose une question, répondez ici puis Entrée", P_CODE);
    }
    Texte *t = &g_sortie;
    int h = z.bottom - z.top, nb = t->nb && !t->lignes[t->nb - 1].n ? t->nb - 1 : t->nb, total = nb * g_ligne + dp(6);
    int max = total > h ? total - h : 0;
    g_sortie_y = entre(g_sortie_y, 0, max);
    g_sortie_suit = g_sortie_y >= max - g_ligne;
    zone(z, K_BLOC, T_SORTIE, NULL);
    if (!nb && !processus_actif()) {
        paragraphe(P_UI, (RECT){z.left + dp(16), z.top + dp(8), z.right - dp(20), z.bottom},
                   g_etat_execution[0] ? L"Le programme n'a rien affiché." : L"Lancez votre programme avec F5 : ce qu'il affiche apparaîtra ici.", g_theme[T_DISCRET], FALSE);
        return;
    }
    dessin_couper(&z);
    Pos a, b;
    texte_bornes(t, &a, &b);
    int x = z.left + dp(16), colonnes = (z.right - x) / g_car + 1;
    for (int i = g_sortie_y / g_ligne; i < nb; i++) {
        int y = z.top + i * g_ligne - g_sortie_y;
        if (y >= z.bottom) break;
        Ligne *l = &t->lignes[i];
        if (texte_a_selection(t) && i >= a.l && i <= b.l) surligner(x, y, i == a.l ? a.c : 0, i == b.l ? b.c : l->n + 1, g_theme[T_SELECTION]);
        int erreur = ligne_erreur(t, i);
        ecrire_code(x, y + g_monte, l->t, l->n < colonnes ? l->n : colonnes, g_theme[erreur ? T_ERREUR : T_TEXTE], FALSE);
        if (erreur) {
            RECT e = rc(x, y, l->n * g_car, g_ligne);
            if (chaude(K_ERREUR, i)) remplir(rc(x, y + g_ligne - dp(3), l->n * g_car, dp(1)), g_theme[T_ERREUR]);
            IntersectRect(&e, &e, &z);
            zone(e, K_ERREUR, i, L"Aller à cette ligne");
        }
    }
    dessin_couper(NULL);
    defil((RECT){z.right - dp(12), z.top, z.right, z.bottom}, &g_sortie_y, total, h, FALSE);
}

static void dessiner_problemes(RECT r) {
    Doc *d = doc();
    int h = dp(30), total = d->nb_fautes * h;
    if (!d->nb_fautes) {
        icone(r.left + dp(14), r.top + dp(6), dp(22), 0xE73E, g_theme[T_REUSSITE], P_ICONE);
        ecrire_dans(P_UI, rc(r.left + dp(42), r.top + dp(6), r.right - r.left, dp(22)), L"Aucune faute d'écriture dans ce programme.", g_theme[T_DISCRET], A_GAUCHE);
        return;
    }
    dessin_couper(&r);
    defil((RECT){r.right - dp(12), r.top, r.right, r.bottom}, &g_problemes_y, total, r.bottom - r.top, FALSE);
    for (int i = 0; i < d->nb_fautes; i++) {
        int y = r.top + i * h - g_problemes_y;
        if (y + h < r.top || y >= r.bottom) continue;
        RECT b = rc(r.left + dp(8), y, r.right - r.left - dp(24), h);
        if (chaude(K_PROBLEME, i) || chaude(K_CORRIGER_FAUTE, i)) arrondi(b, dp(5), g_theme[T_SURVOL]);
        zone(b, K_PROBLEME, i, NULL);
        icone(b.left + dp(4), y, h, 0xE783, g_theme[T_ERREUR], P_ICONE);
        wchar_t ligne[24];
        formater(ligne, 24, L"Ligne %d", d->fautes[i].ligne + 1);
        ecrire_dans(P_UI, rc(b.left + h + dp(8), y, dp(80), h), ligne, g_theme[T_DISCRET], A_GAUCHE);
        int droite = b.right - dp(8);
        if (d->fautes[i].correction) droite -= bouton(-droite, y + dp(3), h - dp(6), K_CORRIGER_FAUTE, i, 0, L"Corriger", B_CADRE, d->fautes[i].correction) + dp(10);
        ecrire_dans(P_UI, (RECT){b.left + h + dp(90), y, droite, y + h}, d->fautes[i].message, g_theme[T_TEXTE], A_GAUCHE);
    }
    dessin_couper(NULL);
}

static void dessiner_variables(RECT r) {
    Texte *t = &g_variables;
    int h = dp(26), nb = t->nb && !t->lignes[t->nb - 1].n ? t->nb - 1 : t->nb;
    if (!nb) {
        paragraphe(P_UI, (RECT){r.left + dp(16), r.top + dp(8), r.right - dp(20), r.bottom}, L"Aucune variable pour l'instant. Avancez d'une ligne avec F10.", g_theme[T_DISCRET], FALSE);
        return;
    }
    dessin_couper(&r);
    defil((RECT){r.right - dp(12), r.top, r.right, r.bottom}, &g_variables_y, nb * h, r.bottom - r.top, FALSE);
    int large = dp(120);
    for (int passe = 0; passe < 2; passe++)
        for (int i = 0; i < nb; i++) {
            Ligne *l = &t->lignes[i];
            int e = 0;
            while (e < l->n && l->t[e] != ' ') e++;
            if (!passe) { if ((e + 3) * g_car > large) large = entre((e + 3) * g_car, dp(120), dp(300)); continue; }
            int y = r.top + i * h - g_variables_y;
            if (y + h < r.top || y >= r.bottom) continue;
            int ty = y + (h - hauteur(P_CODE)) / 2;
            ecrire_code(r.left + dp(16), ty, l->t, e, g_theme[T_SYNTAXE + C_FONCTION], FALSE);
            if (e + 3 < l->n) ecrire_code(r.left + dp(16) + large, ty, l->t + e + 3, entre(l->n - e - 3, 0, (r.right - r.left) / g_car), g_theme[T_TEXTE], FALSE);
        }
    dessin_couper(NULL);
}

static void dessiner_panneau(void) {
    RECT r = g_r.panneau;
    if (r.bottom <= r.top) return;
    remplir(r, g_theme[T_PANNEAU]);
    remplir(rc(r.left, r.top, r.right - r.left, dp(1)), g_theme[T_TRAIT]);
    int h = dp(34), x = r.left + dp(8);
    wchar_t problemes[40];
    formater(problemes, 40, doc()->nb_fautes ? L"Problèmes (%d)" : L"Problèmes", doc()->nb_fautes);
    const wchar_t *noms[] = {L"Résultat", problemes, L"Variables"};
    for (int i = 0; i < (g_dbg || g_onglet_panneau == O_VARIABLES ? 3 : 2); i++) {
        int l = largeur(P_UI_GRAS, noms[i], -1) + dp(24);
        BOOL actif = i == g_onglet_panneau;
        ecrire_dans(P_UI_GRAS, rc(x, r.top, l, h), noms[i], g_theme[actif || chaude(K_ONGLET_PANNEAU, i) ? T_TEXTE : T_DISCRET], A_CENTRE);
        if (actif) arrondi(rc(x + dp(12), r.top + h - dp(3), l - dp(24), dp(3)), dp(1), g_theme[T_ACCENT]);
        zone(rc(x, r.top, l, h), K_ONGLET_PANNEAU, i, NULL);
        x += l;
    }
    int d = r.right - dp(8), b = dp(26), by = r.top + (h - b) / 2;
    d -= bouton(-d, by, b, K_PANNEAU, 0, 0xE8BB, NULL, B_PLAT, L"Masquer (Ctrl+J)");
    if (g_onglet_panneau == O_RESULTAT) {
        d -= bouton(-d, by, b, K_EFFACER_SORTIE, 0, 0xE74D, NULL, B_PLAT, L"Effacer");
        d -= bouton(-d, by, b, K_COPIER_SORTIE, 0, 0xE8C8, NULL, B_PLAT, L"Copier le résultat");
    }
    if (g_etat_execution[0]) {
        BOOL echec = debute(g_etat_execution, L"Erreur") || debute(g_etat_execution, L"Terminé avec") || debute(g_etat_execution, L"Le programme a") || debute(g_etat_execution, L"Lancement");
        ecrire_dans(P_UI, (RECT){x + dp(12), r.top, d - dp(8), r.top + h}, g_etat_execution, g_theme[echec ? T_ERREUR : processus_actif() ? T_ACCENT : T_DISCRET], A_DROITE);
    }
    RECT c = {r.left, r.top + h + dp(2), r.right, r.bottom};
    g_r.contenu = c;
    if (g_onglet_panneau == O_RESULTAT) dessiner_sortie(c);
    else if (g_onglet_panneau == O_PROBLEMES) dessiner_problemes(c);
    else dessiner_variables(c);
    zone((RECT){r.left, r.top - dp(3), r.right, r.top + dp(3)}, K_BORD_PANNEAU, 0, NULL);
}

static void dessiner_etat(void) {
    RECT r = g_r.etat;
    Doc *d = doc();
    remplir(r, g_theme[T_BARRE]);
    int h = r.bottom - r.top, x = r.left + dp(6), dr = r.right - dp(6);
    wchar_t s[80];
    if (d->nb_fautes) formater(s, 80, d->nb_fautes > 1 ? L"%d fautes" : L"%d faute", d->nb_fautes);
    else formater(s, 80, L"Aucune faute");
    int l = dp(34) + largeur(P_PETIT, s, -1);
    RECT b = rc(x, r.top, l, h);
    if (chaude(K_ONGLET_PANNEAU, 10 + O_PROBLEMES)) remplir(b, g_theme[T_SURVOL]);
    icone(x + dp(4), r.top, h, d->nb_fautes ? 0xE783 : 0xE73E, g_theme[d->nb_fautes ? T_ERREUR : T_REUSSITE], P_ICONE_PETITE);
    ecrire_dans(P_PETIT, (RECT){x + dp(28), r.top, b.right, r.bottom}, s, g_theme[T_TEXTE], A_GAUCHE);
    zone(b, K_ONGLET_PANNEAU, 10 + O_PROBLEMES, L"Voir les problèmes");

    Pos a, z;
    texte_bornes(&d->t, &a, &z);
    int choisis = z.l > a.l ? 0 : z.c - a.c;
    wchar_t zoom[20], position[80];
    formater(zoom, 20, L"%d %%", g_zoom);
    if (z.l > a.l) formater(position, 80, L"%d lignes choisies", z.l - a.l + 1);
    else if (choisis) formater(position, 80, L"Ligne %d, colonne %d (%d choisis)", d->t.curseur.l + 1, d->t.curseur.c + 1, choisis);
    else formater(position, 80, L"Ligne %d, colonne %d", d->t.curseur.l + 1, d->t.curseur.c + 1);
    const struct { int commande; const wchar_t *nom, *bulle; } D[] = {
        {K_THEME, g_sombre ? L"Thème sombre" : L"Thème clair", L"Changer de thème"},
        {K_NORMAL, zoom, L"Ctrl+molette pour agrandir, Ctrl+0 pour revenir"},
        {K_ALLER_LIGNE, position, L"Aller à une ligne (Ctrl+G)"},
    };
    for (int i = 0; i < 3; i++) {
        l = largeur(P_PETIT, D[i].nom, -1) + dp(20);
        dr -= l;
        b = rc(dr, r.top, l, h);
        if (chaude(D[i].commande, 200)) remplir(b, g_theme[T_SURVOL]);
        ecrire_dans(P_PETIT, b, D[i].nom, g_theme[T_DISCRET], A_CENTRE);
        zone(b, D[i].commande, 200, D[i].bulle);
    }
}

/* ------------------------------------------------------------------ */
/* dessin : ce qui flotte au-dessus                                   */

static void carte(RECT r) {
    ombre(r);
    cadre(r, dp(8), g_theme[T_TRAIT], g_theme[T_CARTE]);
    zone(r, K_BLOC, T_RIEN, NULL);
}
/* Place une carte pres d'une ligne du code, sans sortir de la fenetre. */
static RECT pres_de(int x, int ligne, int l, int h, BOOL dessus) {
    int y = g_r.code.top + ligne * g_ligne - doc()->y, bas = g_r.etat.top;
    int haut_ = y - h - dp(4), sous = y + g_ligne + dp(4);
    int py = dessus ? (haut_ >= g_r.barre.bottom ? haut_ : sous) : sous + h <= bas ? sous : haut_ >= 0 ? haut_ : bas - h;
    x = entre(x, g_r.code.left + dp(4), g_r.tout.right - l - dp(8));
    return rc(x, py, l, h);
}
static int x_colonne(int c) { return g_r.code.left + gouttiere(doc()) + c * g_car - doc()->x; }

static void dessiner_signature(void) {
    if (!g_a_signature || g_foyer != F_CODE) return;
    wchar_t *nom = en_large(g_signature.nom, -1), *detail = en_large(g_signature.detail, -1);
    wchar_t *fin = wcschr(detail, L')'), *explication = fin ? fin + 1 : detail + wcslen(detail);
    while (*explication == L' ') explication++;
    int n = fin ? (int)(fin - detail) + 1 : 0, l = (int)(wcslen(nom) + (size_t)n) * g_car + dp(24);
    int le = largeur(P_UI, explication, -1) + dp(24);
    if (le > l) l = le;
    l = entre(l, dp(120), g_r.code.right - g_r.code.left - dp(20));
    int h = g_ligne + dp(12) + (*explication ? dp(22) : 0);
    RECT r = pres_de(x_colonne(doc()->t.curseur.c) - dp(30), doc()->t.curseur.l, l, h, TRUE);
    carte(r);
    dessin_couper(&r);
    int x = r.left + dp(12), y = r.top + dp(6) + g_monte, k = (int)wcslen(nom);
    ecrire_code(x, y, nom, k, g_theme[T_SYNTAXE + C_FONCTION], FALSE);
    x += k * g_car;
    for (int i = 0, rang = -1; i < n;) { /* l'argument en cours est mis en avant */
        int j = i;
        BOOL mot = !wcschr(L" (),", detail[i]);
        while (j < n && (!wcschr(L" (),", detail[j])) == mot) j++;
        if (mot) rang++;
        ecrire_code(x + i * g_car, y, detail + i, j - i, g_theme[mot && rang == g_argument ? T_ACCENT : T_DISCRET], mot && rang == g_argument);
        i = j;
    }
    if (*explication) ecrire_dans(P_UI, (RECT){r.left + dp(12), r.bottom - dp(26), r.right - dp(8), r.bottom - dp(6)}, explication, g_theme[T_DISCRET], A_GAUCHE);
    dessin_couper(NULL);
    free(nom);
    free(detail);
}

#define PROPS_VUES 8
static void dessiner_propositions(void) {
    if (!g_nb_props || g_foyer != F_CODE) return;
    int vues = g_nb_props < PROPS_VUES ? g_nb_props : PROPS_VUES, h = dp(26), l = dp(460);
    if (g_prop < g_prop_haut) g_prop_haut = g_prop;
    if (g_prop >= g_prop_haut + vues) g_prop_haut = g_prop - vues + 1;
    RECT r = pres_de(x_colonne(g_prop_debut) - dp(36), doc()->t.curseur.l, l, vues * h + dp(8) + dp(24), FALSE);
    carte(r);
    static const struct { Couleur c; const wchar_t *lettre; } GENRES[] = {
        [P_MOT_CLE] = {T_SYNTAXE + C_MOT_CLE, L"m"}, [P_FONCTION] = {T_SYNTAXE + C_FONCTION, L"f"}, [P_VARIABLE] = {T_SYNTAXE + C_TEXTE, L"v"},
        [P_MODULE] = {T_SYNTAXE + C_MODULE, L"b"}, [P_CLASSE] = {T_SYNTAXE + C_NOMBRE, L"c"},
    };
    for (int i = 0; i < vues; i++) {
        int k = g_prop_haut + i, y = r.top + dp(4) + i * h;
        const Proposition *p = &g_props[k];
        RECT b = rc(r.left + dp(4), y, l - dp(8), h);
        if (k == g_prop) arrondi(b, dp(5), g_theme[T_SELECTION]);
        else if (chaude(K_PROPOSITION, k)) arrondi(b, dp(5), g_theme[T_SURVOL]);
        ecrire_dans(P_UI_GRAS, rc(b.left + dp(4), y, dp(24), h), GENRES[p->genre].lettre, g_theme[GENRES[p->genre].c], A_CENTRE);
        wchar_t *nom = en_large(p->nom, -1), *detail = en_large(p->detail, -1);
        int n = (int)wcslen(nom), x = b.left + dp(32);
        ecrire_code(x, y + (h - hauteur(P_CODE)) / 2, nom, n, g_theme[T_TEXTE], FALSE);
        ecrire_dans(P_PETIT, (RECT){x + n * g_car + dp(14), y, b.right - dp(8), y + h}, detail, g_theme[T_DISCRET], A_DROITE);
        free(nom);
        free(detail);
        zone(b, K_PROPOSITION, k, NULL);
    }
    RECT pied = {r.left + dp(12), r.bottom - dp(26), r.right - dp(12), r.bottom - dp(4)};
    ecrire_dans(P_PETIT, pied, L"Tab pour choisir, flèches pour parcourir", g_theme[T_DISCRET], A_GAUCHE);
}

static void dessiner_faute(void) {
    Doc *d = doc();
    SetRectEmpty(&g_faute_cadre);
    if (g_faute_vue < 0 || g_faute_vue >= d->nb_fautes || g_nb_props) return;
    const Faute *f = &d->fautes[g_faute_vue];
    int de, a, l = entre(largeur(P_UI, f->message, -1) + dp(56), dp(260), dp(520));
    etendue(d, f, &de, &a);
    if (f->correction) l = entre((int)wcslen(f->correction) * g_car + dp(150), l, dp(620));
    int hm = paragraphe(P_UI, rc(0, 0, l - dp(52), 0), f->message, 0, TRUE), h = hm + dp(20) + (f->correction ? dp(44) : 0);
    RECT r = pres_de(x_colonne(de), f->ligne, l, h, FALSE);
    carte(r);
    g_faute_cadre = r;
    icone(r.left + dp(10), r.top + dp(8), dp(22), 0xE783, g_theme[T_ERREUR], P_ICONE);
    paragraphe(P_UI, (RECT){r.left + dp(40), r.top + dp(10), r.right - dp(10), r.bottom}, f->message, g_theme[T_TEXTE], FALSE);
    if (!f->correction) return;
    int y = r.bottom - dp(40), lb = bouton(-(r.right - dp(10)), y, dp(30), K_CORRIGER_FAUTE, g_faute_vue, 0, L"Corriger", B_PRINCIPAL, L"Alt+Entrée");
    RECT c = {r.left + dp(12), y, r.right - lb - dp(20), y + dp(30)};
    const wchar_t *propre = f->correction + wcsspn(f->correction, L" ");
    arrondi(c, dp(5), g_theme[T_FOND]);
    InflateRect(&c, -dp(8), 0);
    dessin_couper(&c);
    int n = (int)wcslen(propre);
    uint8_t *classes = allouer((size_t)n + 1);
    texte_colorer(propre, n, classes);
    for (int i = 0; i < n; i++) ecrire_code(c.left + i * g_car, y + (dp(30) - hauteur(P_CODE)) / 2, propre + i, 1, g_theme[T_SYNTAXE + classes[i]], FALSE);
    free(classes);
    dessin_couper(NULL);
}

static void dessiner_recherche(void) {
    if (!g_recherche) return;
    int l = entre(dp(440), 0, g_r.code.right - g_r.code.left - dp(30)), h = dp(28), haut_ = g_avec_remplace ? dp(80) : dp(44);
    RECT r = rc(g_r.code.right - l - dp(20), g_r.code.top + dp(8), l, haut_);
    carte(r);
    int y = r.top + dp(8), d = r.right - dp(8), total, rang;
    occurrences(&total, &rang);
    d -= bouton(-d, y, h, K_FERMER_RECHERCHE, 0, 0xE8BB, NULL, B_PLAT, L"Fermer (Échap)");
    d -= bouton(-d, y, h, K_SUIVANT, 1, 0xE70D, NULL, B_PLAT, L"Suivant (Entrée)");
    d -= bouton(-d, y, h, K_PRECEDENT, 1, 0xE70E, NULL, B_PLAT, L"Précédent (Maj+Entrée)");
    if (g_casse) arrondi(rc(d - h, y, h, h), dp(5), g_theme[T_SELECTION]);
    else if (chaude(K_CASSE, 0)) arrondi(rc(d - h, y, h, h), dp(5), g_theme[T_SURVOL]);
    ecrire_dans(P_UI, rc(d - h, y, h, h), L"Aa", g_theme[T_TEXTE], A_CENTRE);
    zone(rc(d - h, y, h, h), K_CASSE, 0, L"Distinguer majuscules et minuscules");
    d -= h + dp(4);
    wchar_t s[40] = L"";
    if (g_cherche.n && !total) formater(s, 40, L"aucun");
    else if (g_cherche.n) formater(s, 40, rang ? L"%d sur %d" : L"%.0d%d", rang, total);
    ecrire_dans(P_PETIT, rc(d - dp(70), y, dp(66), h), s, g_theme[g_cherche.n && !total ? T_ERREUR : T_DISCRET], A_DROITE);
    champ_dessiner((RECT){r.left + dp(8), y, d - dp(74), y + h}, &g_cherche, F_RECHERCHE, L"Rechercher", P_UI);
    if (!g_avec_remplace) return;
    y += dp(36);
    int e = r.right - dp(8);
    e -= bouton(-e, y, h, K_REMPLACER_TOUT, 0, 0, L"Tout remplacer", B_CADRE, NULL) + dp(6);
    e -= bouton(-e, y, h, K_REMPLACER_UN, 0, 0, L"Remplacer", B_CADRE, NULL) + dp(6);
    champ_dessiner((RECT){r.left + dp(8), y, e, y + h}, &g_remplace, F_REMPLACE, L"Remplacer par", P_UI);
}

#define CHOIX_VUS 11
static void dessiner_palette(void) {
    if (!g_palette_ouverte) return;
    int l = entre(dp(600), 0, g_r.tout.right - dp(40)), hl = dp(32), vus = g_nb_choix < CHOIX_VUS ? g_nb_choix : CHOIX_VUS;
    RECT r = rc((g_r.tout.right - l) / 2, g_r.barre.bottom + dp(12), l, dp(50) + (vus ? vus : 1) * hl + dp(8));
    zone(g_r.tout, K_PALETTE, -1, NULL); /* un clic a cote ferme */
    carte(r);
    const wchar_t *vide = L"Nom d'un fichier, ou > commande, @ fonction, : ligne, ! exemple";
    champ_dessiner(rc(r.left + dp(8), r.top + dp(8), l - dp(16), dp(34)), &g_palette, F_PALETTE, vide, P_UI);
    RECT z = {r.left, r.top + dp(50), r.right, r.bottom - dp(8)};
    if (!g_nb_choix) ecrire_dans(P_UI, rc(z.left + dp(18), z.top, l, hl), g_palette.t[0] == L':' ? L"Tapez un numéro de ligne" : L"Rien de ce nom", g_theme[T_DISCRET], A_GAUCHE);
    dessin_couper(&z);
    g_palette_y = entre(g_palette_y, 0, (g_nb_choix - vus) * hl);
    for (int i = g_palette_y / hl; i < g_nb_choix; i++) {
        int y = z.top + i * hl - g_palette_y;
        if (y >= z.bottom) break;
        const Choix *c = &g_choix[i];
        RECT b = rc(r.left + dp(8), y, l - dp(16), hl);
        if (i == g_palette_choix) arrondi(b, dp(5), g_theme[T_SELECTION]);
        else if (chaude(K_CHOIX, i)) arrondi(b, dp(5), g_theme[T_SURVOL]);
        int x = b.left + dp(10), n = largeur(P_UI, c->nom, -1);
        ecrire_dans(P_UI, (RECT){x, y, b.right - dp(10), y + hl}, c->nom, g_theme[T_TEXTE], A_GAUCHE);
        wchar_t detail[MAX_PATH];
        formater(detail, MAX_PATH, L"%s", c->detail);
        if (c->genre == G_FICHIER) dossier_de(c->detail, detail);
        if (c->genre != G_EXEMPLE) ecrire_dans(P_PETIT, (RECT){x + n + dp(16), y, b.right - dp(10), y + hl}, detail, g_theme[T_DISCRET], A_DROITE);
        IntersectRect(&b, &b, &z);
        zone(b, K_CHOIX, i, NULL);
    }
    dessin_couper(NULL);
    defil((RECT){r.right - dp(8), z.top, r.right, z.bottom}, &g_palette_y, g_nb_choix * hl, vus * hl, FALSE);
}

static void dessiner_avis(void) {
    if (!g_avis[0]) return;
    int lb = g_avis_bouton[0] ? largeur(P_UI, g_avis_bouton, -1) + dp(34) : 0;
    int l = entre(largeur(P_UI, g_avis, -1) + lb + dp(60), dp(220), g_r.tout.right - dp(40)), h = dp(46);
    RECT r = rc(g_r.tout.right - l - dp(18), g_r.etat.top - h - dp(16), l, h);
    carte(r);
    int d = r.right - dp(8);
    d -= bouton(-d, r.top + dp(9), dp(28), K_FERMER_AVIS, 0, 0xE8BB, NULL, B_PLAT, NULL) + dp(4);
    if (lb) d -= bouton(-d, r.top + dp(9), dp(28), K_AVIS, 0, 0, g_avis_bouton, B_CADRE, NULL) + dp(8);
    ecrire_dans(P_UI, (RECT){r.left + dp(16), r.top, d, r.bottom}, g_avis, g_theme[T_TEXTE], A_GAUCHE);
}

static void dessiner_bulle(void) {
    if (!g_bulle) return;
    for (int i = g_nb_zones - 1; i >= 0; i--) {
        if (!PtInRect(&g_zones[i].r, g_souris)) continue;
        const wchar_t *s = g_zones[i].bulle;
        if (!s) return;
        int l = entre(largeur(P_PETIT, s, -1) + dp(20), 0, g_r.tout.right - dp(12)), h = dp(26);
        int x = entre(g_souris.x - l / 2, dp(6), g_r.tout.right - l - dp(6)), y = g_souris.y + dp(22);
        if (y + h > g_r.tout.bottom) y = g_souris.y - h - dp(10);
        RECT r = rc(x, y, l, h);
        ombre(r);
        cadre(r, dp(5), g_theme[T_TRAIT], g_theme[T_CARTE]);
        ecrire_dans(P_PETIT, r, s, g_theme[T_TEXTE], A_CENTRE);
        return;
    }
}

static void disposer(void) {
    RECT t;
    GetClientRect(g_fenetre, &t);
    g_r.tout = t;
    g_l_cote = entre(g_l_cote, 150, 500);
    int cote = g_cote && t.right > dp(620) ? dp(g_l_cote) : 0;
    g_r.barre = rc(0, 0, t.right, dp(46));
    g_r.etat = rc(0, t.bottom - dp(26), t.right, dp(26));
    g_r.cote = (RECT){0, g_r.barre.bottom, cote, g_r.etat.top};
    g_r.onglets = (RECT){cote, g_r.barre.bottom, t.right, g_r.barre.bottom + dp(36)};
    int milieu = g_r.etat.top - g_r.onglets.bottom, h = g_panneau ? entre(dp(g_h_panneau), dp(100), milieu - dp(80)) : 0;
    if (h < 0) h = 0;
    g_r.panneau = (RECT){cote, g_r.etat.top - h, t.right, g_r.etat.top};
    g_r.code = (RECT){cote, g_r.onglets.bottom, t.right, g_r.panneau.top};
}

static void dessiner(HDC ecran) {
    static int caret_h;
    disposer();
    HDC dc = dessin_image(ecran, g_r.tout.right, g_r.tout.bottom);
    if (!dc) return;
    g_nb_zones = g_nb_defils = 0;
    g_caret = (POINT){-100, -100};
    dessiner_code();
    dessiner_onglets();
    dessiner_cote();
    dessiner_barre();
    dessiner_panneau();
    dessiner_etat();
    dessiner_signature();
    dessiner_propositions();
    dessiner_faute();
    dessiner_recherche();
    dessiner_avis();
    dessiner_palette();
    dessiner_bulle();
    GdiFlush();
    BitBlt(ecran, 0, 0, g_r.tout.right, g_r.tout.bottom, dc, 0, 0, SRCCOPY);
    if (GetFocus() == g_fenetre) {
        if (g_caret_h != caret_h || !g_caret_h) {
            CreateCaret(g_fenetre, NULL, dp(2), g_caret_h ? g_caret_h : g_ligne);
            ShowCaret(g_fenetre);
            caret_h = g_caret_h;
        }
        SetCaretPos(g_caret.x, g_caret.y);
    } else caret_h = 0;
}

/* ------------------------------------------------------------------ */
/* commandes                                                          */

static void teinter(void) {
    dessin_theme(g_sombre);
    BOOL s = g_sombre;
    Couleur c = g_theme[T_BARRE];
    COLORREF barre = RGB(c >> 16 & 255, c >> 8 & 255, c & 255);
    /* bibliotheque prise dans le dossier de Windows, jamais a cote de l'editeur */
    HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    typedef HRESULT(WINAPI * Attribut)(HWND, DWORD, LPCVOID, DWORD);
    Attribut attribut = dwm ? (Attribut)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute") : NULL;
    if (attribut) {
        if (FAILED(attribut(g_fenetre, 20, &s, sizeof(s)))) attribut(g_fenetre, 19, &s, sizeof(s));
        attribut(g_fenetre, 35, &barre, sizeof(barre)); /* Windows 11 */
    }
    /* menus sombres : fonction sans nom de uxtheme, presente depuis Windows 10 1903 */
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    OSVERSIONINFOW v = {.dwOSVersionInfoSize = sizeof(v)};
    typedef LONG(WINAPI * Version)(OSVERSIONINFOW *);
    Version lire = (Version)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (ux && lire && !lire(&v) && v.dwBuildNumber >= 18362) {
        typedef int(WINAPI * Mode)(int);
        typedef void(WINAPI * Vider)(void);
        Mode mode = (Mode)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
        Vider vider = (Vider)(void *)GetProcAddress(ux, MAKEINTRESOURCEA(136));
        if (mode) mode(g_sombre ? 2 : 3);
        if (vider) vider();
    }
    redessiner();
}

static void menu(int i, POINT p) {
    HMENU m = CreatePopupMenu(), recents = NULL;
    for (int k = 0; k < NB_COMMANDES; k++) {
        const Commande *c = &COMMANDES[k];
        if (c->menu != i || ((c->id == K_MAJ || c->id == K_MAJ_AUTO) && du_store())) continue;
        if (!c->id) { AppendMenuW(m, MF_SEPARATOR, 0, NULL); continue; }
        if (c->id == K_RECENTS) {
            recents = CreatePopupMenu();
            for (int j = 0; j < g_nb_recents; j++) AppendMenuW(recents, MF_STRING, 5000 + (UINT)j, g_recents[j]);
            AppendMenuW(recents, MF_SEPARATOR, 0, NULL);
            AppendMenuW(recents, MF_STRING, K_EFFACER_RECENTS, L"Effacer la liste");
            AppendMenuW(m, MF_POPUP | (g_nb_recents ? 0 : MF_GRAYED), (UINT_PTR)recents, c->nom);
            continue;
        }
        wchar_t s[120];
        formater(s, 120, L"%s\t%s", c->nom, c->raccourci);
        UINT etat = possible(c->id) ? 0 : MF_GRAYED;
        if ((c->id == K_COTE && g_cote) || (c->id == K_PANNEAU && g_panneau) || (c->id == K_MAJ_AUTO && g_maj_auto)) etat |= MF_CHECKED;
        AppendMenuW(m, MF_STRING | etat, (UINT_PTR)c->id, s);
    }
    ClientToScreen(g_fenetre, &p);
    int r = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, p.x, p.y, g_fenetre, NULL);
    DestroyMenu(m);
    if (r >= 5000) executer(K_RECENT, r - 5000);
    else if (r) executer(r, 0);
}

static void menu_code(POINT p) {
    static const int L[] = {K_CORRIGER, 0, K_COUPER, K_COPIER, K_COLLER, K_TOUT, 0, K_COMMENTER, K_POINT, 0, K_LANCER};
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < 11; i++) {
        if (L[i] == K_CORRIGER && faute_de(doc(), doc()->t.curseur.l) < 0) { i++; continue; }
        if (!L[i]) { AppendMenuW(m, MF_SEPARATOR, 0, NULL); continue; }
        for (int k = 0; k < NB_COMMANDES; k++) {
            if (COMMANDES[k].id != L[i] || COMMANDES[k].menu < 0) continue;
            wchar_t s[120];
            formater(s, 120, L"%s\t%s", COMMANDES[k].nom, COMMANDES[k].raccourci);
            AppendMenuW(m, MF_STRING | (possible(L[i]) ? 0 : MF_GRAYED), (UINT_PTR)L[i], s);
        }
    }
    ClientToScreen(g_fenetre, &p);
    int r = TrackPopupMenuEx(m, TPM_RETURNCMD, p.x, p.y, g_fenetre, NULL);
    DestroyMenu(m);
    if (r) executer(r, 0);
}

static void zoomer(int z) {
    g_zoom = entre(z, 60, 300);
    reglage_ecrire(L"Zoom", g_zoom);
    dessin_polices(g_zoom);
    disposer();
    montrer_curseur(FALSE);
    redessiner();
}

static void point_arret(int ligne) {
    Doc *d = doc();
    for (int i = 0; i < d->nb_points; i++)
        if (d->points[i] == ligne) { d->points[i] = d->points[--d->nb_points]; redessiner(); return; }
    if (ligne < 0 || ligne >= d->t.nb) return;
    Ligne *l = &d->t.lignes[ligne];
    int c = 0;
    while (c < l->n && l->t[c] == ' ') c++;
    if (c == l->n || l->t[c] == '#') { avis(0, NULL, L"Un point d'arrêt se met sur une ligne de code."); return; }
    if (d->nb_points == POINTS_MAX) { avis(0, NULL, L"Trop de points d'arrêt."); return; }
    d->points[d->nb_points++] = ligne;
    redessiner();
}

static void choisir_dossier(void) {
    BROWSEINFOW b = {.hwndOwner = g_fenetre, .lpszTitle = L"Dossier à afficher à gauche", .ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE};
    PIDLIST_ABSOLUTE p = SHBrowseForFolderW(&b);
    wchar_t chemin[MAX_PATH];
    if (!p) return;
    if (SHGetPathFromIDListW(p, chemin)) { g_cote = TRUE; arbre_choisir(chemin); }
    CoTaskMemFree(p);
}

static void ouvrir_dehors(const wchar_t *quoi) {
    if ((INT_PTR)ShellExecuteW(g_fenetre, L"open", quoi, NULL, NULL, SW_SHOWNORMAL) <= 32) avis(0, NULL, L"Windows n'a pas pu ouvrir %s", quoi);
}

static void executer(int commande, int valeur) {
    Doc *actuel = doc();
    if (!possible(commande)) return;
    switch (commande) {
        case K_NOUVEAU: doc_nouveau(L"sans titre.elg"); break;
        case K_OUVRIR: {
            wchar_t chemin[MAX_PATH] = L"";
            if (choisir_fichier(FALSE, GENRES_ELG, L"elg", chemin)) doc_ouvrir(chemin, FALSE);
            break;
        }
        case K_DOSSIER: choisir_dossier(); break;
        case K_REMONTER: {
            wchar_t parent[MAX_PATH];
            dossier_de(g_dossier, parent);
            if (!wcschr(parent, L'\\')) wcscat(parent, L"\\");
            arbre_choisir(parent);
            break;
        }
        case K_ENREGISTRER: doc_enregistrer(actuel, FALSE); break;
        case K_ENREGISTRER_SOUS: doc_enregistrer(actuel, TRUE); break;
        case K_FERMER: doc_fermer(g_actif_doc); break;
        case K_FERMER_ONGLET: doc_fermer(valeur); break;
        case K_QUITTER: PostMessageW(g_fenetre, WM_CLOSE, 0, 0); break;
        case K_RECENT: if (valeur < g_nb_recents) { wchar_t c[MAX_PATH]; wcscpy(c, g_recents[valeur]); doc_ouvrir(c, FALSE); } break;
        case K_EFFACER_RECENTS: recents_effacer(); break;
        case K_ANNULER: fermer_suggestions(); g_foyer = F_CODE; MODIFIER(texte_annuler(&d->t)); break;
        case K_RETABLIR: fermer_suggestions(); g_foyer = F_CODE; MODIFIER(texte_retablir(&d->t)); break;
        case K_COUPER: copier(TRUE); break;
        case K_COPIER: copier(FALSE); break;
        case K_COLLER: coller(); break;
        case K_TOUT:
            if (champ()) { champ()->ancre = 0; champ()->curseur = champ()->n; }
            else texte_tout_choisir(g_foyer == F_SORTIE ? &g_sortie : &actuel->t);
            break;
        case K_CHERCHER: ouvrir_recherche(FALSE); break;
        case K_REMPLACER: ouvrir_recherche(TRUE); break;
        case K_SUIVANT: occurrence(1, FALSE); break;
        case K_PRECEDENT: occurrence(-1, FALSE); break;
        case K_FERMER_RECHERCHE: g_recherche = FALSE; g_foyer = F_CODE; break;
        case K_CASSE: g_casse = !g_casse; break;
        case K_REMPLACER_UN: remplacer_un(); break;
        case K_REMPLACER_TOUT: {
            int n = 0;
            if (!g_cherche.n) break;
            MODIFIER(n = texte_remplacer_tout(&d->t, g_cherche.t, g_cherche.n, g_remplace.t, g_remplace.n, g_casse));
            avis(n ? K_ANNULER : 0, n ? L"Annuler" : NULL, n > 1 ? L"%d remplacements" : n ? L"%d remplacement" : L"Rien à remplacer", n);
            break;
        }
        case K_COMMENTER: MODIFIER(texte_commenter(&d->t)); break;
        case K_DUPLIQUER: MODIFIER(texte_dupliquer(&d->t)); break;
        case K_MONTER: MODIFIER(texte_bouger_lignes(&d->t, -1)); break;
        case K_DESCENDRE: MODIFIER(texte_bouger_lignes(&d->t, 1)); break;
        case K_SUPPRIMER: MODIFIER(texte_supprimer_lignes(&d->t)); break;
        case K_CORRIGER: corriger(faute_de(actuel, actuel->t.curseur.l)); break;
        case K_CORRIGER_FAUTE: corriger(valeur); break;
        case K_PROPOSER: g_foyer = F_CODE; proposer(TRUE); break;
        case K_PROPOSITION: if (valeur < g_nb_props) { Proposition p = g_props[valeur]; int debut = g_prop_debut; fermer_suggestions(); MODIFIER(texte_accepter(&d->t, &p, debut)); signer(); } break;
        case K_PALETTE: if (valeur < 0) palette_fermer(); else palette_ouvrir(L">"); break;
        case K_ALLER_FICHIER: palette_ouvrir(L""); break;
        case K_ALLER_REPERE: palette_ouvrir(L"@"); break;
        case K_ALLER_LIGNE: palette_ouvrir(L":"); break;
        case K_EXEMPLE: palette_ouvrir(L"!"); break;
        case K_CHOIX: palette_valider(valeur); break;
        case K_COTE: g_cote = !g_cote; reglage_ecrire(L"Cote", g_cote); break;
        case K_PANNEAU: g_panneau = !g_panneau; reglage_ecrire(L"Panneau", g_panneau); if (!g_panneau && g_foyer == F_SAISIE) g_foyer = F_CODE; break;
        case K_THEME: g_sombre = !g_sombre; reglage_ecrire(L"Sombre", g_sombre); teinter(); break;
        case K_GRAND: zoomer(g_zoom + 10); break;
        case K_PETIT: zoomer(g_zoom - 10); break;
        case K_NORMAL: zoomer(100); break;
        case K_ONGLET: activer(valeur); break;
        case K_ONGLET_SUIVANT: activer((g_actif_doc + 1) % g_nb_docs); break;
        case K_ONGLET_PRECEDENT: activer((g_actif_doc + g_nb_docs - 1) % g_nb_docs); break;
        case K_LANCER: lancer(LANCER); break;
        case K_DEBOGUER: lancer(DEBOGUER); break;
        case K_CONSTRUIRE: lancer(CONSTRUIRE); break;
        case K_ARRETER: g_arret_demande = TRUE; processus_arreter(); break;
        case K_CONTINUER: if (g_dbg_doc) dbg_avancer(L"c"); break;
        case K_PAS: dbg_avancer(L"n"); break;
        case K_POINT: point_arret(actuel->t.curseur.l); break;
        case K_PROBLEME_SUIVANT: {
            int suivante = -1, premiere_ = 0;
            for (int i = 0; i < actuel->nb_fautes; i++) {
                if (actuel->fautes[i].ligne < actuel->fautes[premiere_].ligne) premiere_ = i;
                if (actuel->fautes[i].ligne > actuel->t.curseur.l && (suivante < 0 || actuel->fautes[i].ligne < actuel->fautes[suivante].ligne)) suivante = i;
            }
            if (suivante < 0) suivante = premiere_;
            aller(actuel, actuel->fautes[suivante].ligne, -1);
            g_faute_vue = suivante;
            break;
        }
        case K_PROBLEME: if (valeur < actuel->nb_fautes) { aller(actuel, actuel->fautes[valeur].ligne, -1); g_faute_vue = valeur; } break;
        case K_ERREUR: suivre_erreur(valeur); break;
        case K_REPERE: aller(actuel, valeur, -1); break;
        case K_ENTREE:
            if (valeur >= g_nb_arbre) break;
            if (!g_arbre[valeur].dossier) { doc_ouvrir(g_arbre[valeur].chemin, FALSE); break; }
            {
                int k = ouvert(g_arbre[valeur].chemin);
                if (k >= 0) wcscpy(g_ouverts[k], g_ouverts[--g_nb_ouverts]);
                else if (g_nb_ouverts < 64) wcscpy(g_ouverts[g_nb_ouverts++], g_arbre[valeur].chemin);
                arbre_relire();
            }
            break;
        case K_ONGLET_PANNEAU:
            if (valeur >= 10 && g_panneau && g_onglet_panneau == valeur - 10) { g_panneau = FALSE; break; }
            panneau_montrer(valeur % 10);
            break;
        case K_EFFACER_SORTIE: texte_charger(&g_sortie, NULL, 0); if (!processus_actif()) g_etat_execution[0] = 0; break;
        case K_COPIER_SORTIE: {
            int n;
            u16 *s = texte_tout(&g_sortie, 0, &n);
            presse_ecrire(s, n);
            free(s);
            avis(0, NULL, L"Résultat copié");
            break;
        }
        case K_VOIR_EXE: {
            wchar_t arguments[MAX_PATH + 16], explorateur[MAX_PATH];
            /* chemin complet : sinon un explorer.exe pose a cote du programme passerait avant */
            UINT k = GetWindowsDirectoryW(explorateur, MAX_PATH - 16);
            if (!k || k >= MAX_PATH - 16) break;
            wcscat(explorateur, L"\\explorer.exe");
            formater(arguments, MAX_PATH + 16, L"/select,\"%s\"", g_exe);
            ShellExecuteW(g_fenetre, NULL, explorateur, arguments, NULL, SW_SHOWNORMAL);
            break;
        }
        case K_AVIS: g_avis[0] = 0; executer(g_avis_commande, 0); break;
        case K_FERMER_AVIS: g_avis[0] = 0; break;
        case K_VOIR_VERSION: ouvrir_dehors(VERSIONS); break;
        case K_GUIDE: ouvrir_dehors(GUIDE); break;
        case K_JOURNAL: ouvrir_dehors(journal_chemin()); break;
        case K_MAJ: avis(0, NULL, L"Recherche en cours..."); maj_chercher(TRUE); break;
        case K_MAJ_AUTO:
            g_a_installer = g_maj_auto = !g_maj_auto;
            reglage_ecrire(L"MajAuto", g_maj_auto);
            avis(0, NULL, g_maj_auto ? L"L'éditeur se mettra à jour tout seul." : L"L'éditeur ne se mettra plus à jour tout seul.");
            break;
        case K_INSTALLER:
            g_relancer = TRUE;
            SendMessageW(g_fenetre, WM_CLOSE, 0, 0);
            g_relancer = FALSE; /* fermeture refusee */
            return;
        case K_APROPOS:
            demander(L"Easy Language " VERSION_LARGE, L"Le langage qui se lit en français.\n\nCréé par Abiye Enzo. Logiciel libre, sous licence MIT.", L"Fermer", NULL, MAKEINTRESOURCEW(IDI_ICONE));
            break;
        case K_MENU: {
            for (int i = 0; i < g_nb_zones; i++)
                if (g_zones[i].commande == K_MENU && g_zones[i].valeur == valeur) { menu(valeur, (POINT){g_zones[i].r.left, g_zones[i].r.bottom + dp(2)}); break; }
            break;
        }
        default: break;
    }
    redessiner();
}

/* ------------------------------------------------------------------ */
/* clavier                                                            */

static BOOL touche(int vk) {
    BOOL ctrl = enfoncee(VK_CONTROL), maj = enfoncee(VK_SHIFT), alt = enfoncee(VK_MENU);
    int avec = (ctrl ? CTRL : 0) | (maj ? MAJ : 0) | (alt ? ALT : 0);
    Doc *d = doc();
    g_bulle = FALSE;

    if (g_palette_ouverte) {
        int pas = vk == VK_DOWN ? 1 : vk == VK_UP ? -1 : vk == VK_NEXT ? CHOIX_VUS : vk == VK_PRIOR ? -CHOIX_VUS : 0;
        if (vk == VK_ESCAPE) { palette_fermer(); return TRUE; }
        if (vk == VK_RETURN) { palette_valider(g_palette_choix); return TRUE; }
        if (pas) {
            g_palette_choix = entre(g_palette_choix + pas, 0, g_nb_choix - 1);
            int y = g_palette_choix * dp(32), vue = CHOIX_VUS * dp(32);
            if (y < g_palette_y) g_palette_y = y;
            if (y + dp(32) > g_palette_y + vue) g_palette_y = y + dp(32) - vue;
            redessiner();
            return TRUE;
        }
    }
    if (g_nb_props && g_foyer == F_CODE && !ctrl && !alt) {
        if (vk == VK_ESCAPE) { fermer_suggestions(); redessiner(); return TRUE; }
        if (vk == VK_DOWN || vk == VK_UP) { g_prop = (g_prop + (vk == VK_DOWN ? 1 : g_nb_props - 1)) % g_nb_props; g_prop_choisie = TRUE; redessiner(); return TRUE; }
        /* Entree passe a la ligne, sauf si l'on a parcouru la liste */
        if (!maj && (vk == VK_TAB || (vk == VK_RETURN && g_prop_choisie))) { executer(K_PROPOSITION, g_prop); return TRUE; }
    }
    if (vk == VK_ESCAPE) {
        if (g_faute_vue >= 0 || g_a_signature) { g_faute_vue = -1; g_a_signature = FALSE; }
        else if (g_recherche) { g_recherche = FALSE; g_foyer = F_CODE; }
        else if (g_avis[0]) g_avis[0] = 0;
        else if (g_foyer != F_CODE) g_foyer = F_CODE;
        else texte_placer(&d->t, d->t.curseur, 0);
        redessiner();
        return TRUE;
    }
    BOOL dans_code = g_foyer == F_CODE;
    for (int i = 0; i < NB_COMMANDES; i++) {
        const Commande *c = &COMMANDES[i];
        if (!c->touche || c->touche != vk || c->avec != avec) continue;
        if (!dans_code && (c->id == K_COMMENTER || c->id == K_DUPLIQUER || c->id == K_MONTER || c->id == K_DESCENDRE || c->id == K_SUPPRIMER)) return TRUE;
        if (c->id != K_PROPOSER && c->id != K_COPIER) fermer_suggestions();
        executer(c->id, 0);
        return TRUE;
    }
    if (alt) return FALSE;

    Champ *c = champ();
    if (c) {
        if (vk == VK_RETURN) {
            if (g_foyer == F_SAISIE) repondre();
            else if (g_foyer == F_RECHERCHE) occurrence(maj ? -1 : 1, FALSE);
            else if (g_foyer == F_REMPLACE) remplacer_un();
            return TRUE;
        }
        if (vk == VK_TAB && g_recherche && g_avec_remplace) { g_foyer = g_foyer == F_RECHERCHE ? F_REMPLACE : F_RECHERCHE; redessiner(); return TRUE; }
        return champ_touche(c, vk, ctrl, maj);
    }

    Texte *t = dans_code ? &d->t : &g_sortie;
    int page = (dans_code ? vue_code() : g_r.contenu.bottom - g_r.contenu.top) / g_ligne - 1;
    int sens = -1, lignes = 1;
    switch (vk) {
        case VK_LEFT: sens = D_GAUCHE; break;
        case VK_RIGHT: sens = D_DROITE; break;
        case VK_UP: if (ctrl) { d->y -= g_ligne; redessiner(); return TRUE; } sens = D_HAUT; break;
        case VK_DOWN: if (ctrl) { d->y += g_ligne; redessiner(); return TRUE; } sens = D_BAS; break;
        case VK_PRIOR: sens = D_HAUT; lignes = page > 1 ? page : 1; break;
        case VK_NEXT: sens = D_BAS; lignes = page > 1 ? page : 1; break;
        case VK_HOME: sens = D_DEBUT; break;
        case VK_END: sens = D_FIN; break;
        default: break;
    }
    if (sens >= 0) {
        texte_deplacer(t, sens, ctrl, maj, lignes);
        g_nb_props = 0;
        if (dans_code) curseur_bouge();
        else {
            int y = t->curseur.l * g_ligne, h = g_r.contenu.bottom - g_r.contenu.top;
            if (y < g_sortie_y) g_sortie_y = y;
            if (y + g_ligne > g_sortie_y + h) g_sortie_y = y + g_ligne - h;
            redessiner();
        }
        return TRUE;
    }
    if (!dans_code) return FALSE;
    switch (vk) {
        case VK_RETURN: fermer_suggestions(); MODIFIER(texte_entree(&d->t)); return TRUE;
        case VK_TAB: fermer_suggestions(); MODIFIER(texte_tabulation(&d->t, maj)); return TRUE;
        case VK_BACK: {
            BOOL ouvertes = g_nb_props > 0;
            MODIFIER(texte_effacer(&d->t, 1, ctrl));
            if (ouvertes) proposer(FALSE);
            if (g_a_signature) signer();
            return TRUE;
        }
        case VK_DELETE: fermer_suggestions(); MODIFIER(texte_effacer(&d->t, 0, ctrl)); return TRUE;
        default: return FALSE;
    }
}

static void caractere(wchar_t c) {
    if (c < 32 || c == 127 || (enfoncee(VK_CONTROL) && !enfoncee(VK_MENU))) return;
    if (g_foyer == F_SORTIE) g_foyer = processus_actif() ? F_SAISIE : F_CODE;
    Champ *ch = champ();
    if (ch) { champ_mettre(ch, &c, 1); champ_change(); return; }
    MODIFIER(texte_taper(&d->t, c));
    if (iswalnum(c) || c == L'_' || c == L'.') proposer(FALSE);
    else g_nb_props = 0;
    signer();
}

/* ------------------------------------------------------------------ */
/* souris                                                             */

static const Zone *zone_sous(POINT p) {
    for (int i = g_nb_zones - 1; i >= 0; i--) if (PtInRect(&g_zones[i].r, p)) return &g_zones[i];
    return NULL;
}
static Pos pos_code(POINT p) {
    Doc *d = doc();
    int y = p.y - g_r.code.top + d->y, x = p.x - x_colonne(0) + g_car / 2;
    if (y < 0) y = 0;
    if (x < 0) x = 0;
    return texte_borner(&d->t, (Pos){y / g_ligne, x / g_car});
}
static Pos pos_sortie(POINT p) {
    int y = p.y - g_r.contenu.top + g_sortie_y, x = p.x - g_r.contenu.left - dp(16) + g_car / 2;
    return texte_borner(&g_sortie, (Pos){y < 0 ? 0 : y / g_ligne, x < 0 ? 0 : x / g_car});
}
static int champ_pos(const Champ *c, int x) {
    int police = c == &g_saisie ? P_CODE : P_UI, i = 0;
    while (i < c->n && largeur(police, c->t, i + 1) - (largeur(police, c->t, i + 1) - largeur(police, c->t, i)) / 2 < x) i++;
    return i;
}

static void appuyer(POINT p, int clics) {
    const Zone *trouvee = zone_sous(p);
    g_bulle = FALSE;
    KillTimer(g_fenetre, M_BULLE);
    if (!trouvee) return;
    Zone z = *trouvee;
    g_tire.quoi = T_RIEN;
    switch (z.commande) {
        case K_BLOC:
            if (z.valeur == T_CODE) {
                Doc *d = doc();
                Pos q = pos_code(p);
                g_foyer = F_CODE;
                fermer_suggestions();
                g_faute_vue = -1;
                if (clics == 2) texte_choisir_mot(&d->t, q);
                else if (clics == 3) { texte_placer(&d->t, (Pos){q.l, 0}, 0); texte_placer(&d->t, q.l + 1 < d->t.nb ? (Pos){q.l + 1, 0} : (Pos){q.l, d->t.lignes[q.l].n}, 1); }
                else { texte_placer(&d->t, q, enfoncee(VK_SHIFT)); g_tire.quoi = T_CODE; }
            } else if (z.valeur == T_SORTIE) {
                g_foyer = F_SORTIE;
                if (clics == 2) texte_choisir_mot(&g_sortie, pos_sortie(p));
                else { texte_placer(&g_sortie, pos_sortie(p), enfoncee(VK_SHIFT)); g_tire.quoi = T_SORTIE; }
            }
            break;
        case K_GOUTTIERE: point_arret((p.y - g_r.code.top + doc()->y) / g_ligne); return;
        case K_CHAMP: {
            g_foyer = (Foyer)z.valeur;
            Champ *c = champ();
            c->curseur = champ_pos(c, p.x - z.r.left - dp(9) + c->x);
            if (!enfoncee(VK_SHIFT)) c->ancre = c->curseur;
            if (clics > 1) { c->ancre = 0; c->curseur = c->n; }
            else { g_tire.quoi = T_CHAMP; g_tire.origine = z.r.left + dp(9); }
            break;
        }
        case K_DEFIL: {
            Defil *d = &g_defils[z.valeur];
            int long_ = d->plat ? d->piste.right - d->piste.left : d->piste.bottom - d->piste.top;
            int taille = entre(MulDiv(long_, d->vue, d->total), dp(28), long_), ou = MulDiv(long_ - taille, *d->y, d->total - d->vue);
            int s = d->plat ? p.x - d->piste.left : p.y - d->piste.top;
            if (s < ou || s > ou + taille) *d->y = MulDiv(s - taille / 2, d->total - d->vue, long_ - taille > 0 ? long_ - taille : 1);
            g_tire.quoi = T_DEFIL;
            g_tire.indice = z.valeur;
            g_tire.depart = d->plat ? p.x : p.y;
            g_tire.origine = *d->y;
            break;
        }
        case K_BORD_COTE: g_tire.quoi = T_COTE; break;
        case K_BORD_PANNEAU: g_tire.quoi = T_PANNEAU_H; break;
        case K_FERMER_ONGLET: case K_MENU: default: executer(z.commande, z.valeur); return;
    }
    if (g_tire.quoi) SetCapture(g_fenetre);
    redessiner();
}

static void tirer(POINT p) {
    switch (g_tire.quoi) {
        case T_CODE: texte_placer(&doc()->t, pos_code(p), 1); montrer_curseur(FALSE); break;
        case T_SORTIE: texte_placer(&g_sortie, pos_sortie(p), 1); break;
        case T_CHAMP: if (champ()) champ()->curseur = champ_pos(champ(), p.x - g_tire.origine + champ()->x); break;
        case T_DEFIL: {
            if (g_tire.indice >= g_nb_defils) break;
            Defil *d = &g_defils[g_tire.indice];
            int long_ = d->plat ? d->piste.right - d->piste.left : d->piste.bottom - d->piste.top;
            int taille = entre(MulDiv(long_, d->vue, d->total), dp(28), long_);
            if (long_ > taille) *d->y = g_tire.origine + MulDiv((d->plat ? p.x : p.y) - g_tire.depart, d->total - d->vue, long_ - taille);
            break;
        }
        case T_COTE: g_l_cote = entre(MulDiv(p.x, 96, g_dpi), 150, 500); break;
        case T_PANNEAU_H: g_h_panneau = entre(MulDiv(g_r.etat.top - p.y, 96, g_dpi), 100, 900); break;
        default: return;
    }
    redessiner();
}

static void survoler(POINT p) {
    g_souris = p;
    const Zone *z = zone_sous(p);
    int c = z ? z->commande : 0, v = z ? z->valeur : 0;
    if (c != g_chaude_c || v != g_chaude_v) {
        g_chaude_c = c;
        g_chaude_v = v;
        g_bulle = FALSE;
        if (z && z->bulle) SetTimer(g_fenetre, M_BULLE, 500, NULL);
        else KillTimer(g_fenetre, M_BULLE);
        redessiner();
    } else if (c == K_GOUTTIERE) redessiner();
    /* message d'une faute, tant que la souris reste dessus ou sur la carte */
    RECT garde = g_faute_cadre;
    InflateRect(&garde, dp(6), dp(8));
    if (g_faute_vue >= 0 && PtInRect(&garde, p)) return;
    int vue = -1;
    if (c == K_BLOC && v == T_CODE) {
        Doc *d = doc();
        int f = faute_de(d, (p.y - g_r.code.top + d->y) / g_ligne);
        if (f >= 0 && p.x >= x_colonne(0) - dp(10)) vue = f;
    }
    if (vue != g_faute_vue && (vue >= 0 || !IsRectEmpty(&g_faute_cadre))) { g_faute_vue = vue; redessiner(); }
}

static void molette(int delta, POINT p, BOOL horizontale) {
    int pas = MulDiv(delta, g_ligne * 3, WHEEL_DELTA);
    if (enfoncee(VK_CONTROL)) { zoomer(g_zoom + (delta > 0 ? 10 : -10)); return; }
    if (g_palette_ouverte) { g_palette_y -= pas; redessiner(); return; }
    if (g_nb_props) { g_prop = entre(g_prop + (delta > 0 ? -1 : 1), 0, g_nb_props - 1); g_prop_choisie = TRUE; redessiner(); return; }
    Doc *d = doc();
    if (PtInRect(&g_r.cote, p)) g_cote_y -= pas;
    else if (PtInRect(&g_r.panneau, p)) *(g_onglet_panneau == O_RESULTAT ? &g_sortie_y : g_onglet_panneau == O_PROBLEMES ? &g_problemes_y : &g_variables_y) -= pas;
    else if (horizontale) d->x += pas;
    else if (enfoncee(VK_SHIFT)) d->x -= pas;
    else d->y -= pas;
    g_faute_vue = -1;
    redessiner();
}

static BOOL curseur_souris(void) {
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(g_fenetre, &p);
    const Zone *z = zone_sous(p);
    LPCWSTR forme = IDC_ARROW;
    if (z && ((z->commande == K_BLOC && z->valeur != T_RIEN) || z->commande == K_CHAMP)) forme = IDC_IBEAM;
    if (z && z->commande == K_BLOC && z->valeur == T_SORTIE && !g_sortie.nb) forme = IDC_ARROW;
    if (z && z->commande == K_BORD_COTE) forme = IDC_SIZEWE;
    if (z && z->commande == K_BORD_PANNEAU) forme = IDC_SIZENS;
    if (z && (z->commande == K_ERREUR || z->commande == K_RECENT)) forme = IDC_HAND;
    SetCursor(LoadCursorW(NULL, forme));
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* fenetre                                                            */

static UINT dpi_de(HWND f) {
    typedef UINT(WINAPI * Lire)(HWND);
    Lire lire = (Lire)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (lire && f) return lire(f);
    HDC dc = GetDC(NULL);
    int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return (UINT)d;
}

static void fenetre_garder(void) {
    WINDOWPLACEMENT w = {.length = sizeof(w)};
    if (!GetWindowPlacement(g_fenetre, &w)) return;
    RECT r = w.rcNormalPosition;
    reglage_ecrire(L"X", r.left);
    reglage_ecrire(L"Y", r.top);
    reglage_ecrire(L"L", r.right - r.left);
    reglage_ecrire(L"H", r.bottom - r.top);
    reglage_ecrire(L"Agrandie", w.showCmd == SW_SHOWMAXIMIZED);
    reglage_ecrire(L"LargeurCote", g_l_cote);
    reglage_ecrire(L"HauteurPanneau", g_h_panneau);
}

static LRESULT CALLBACK procedure(HWND f, UINT m, WPARAM w, LPARAM l) {
    static DWORD dernier_clic;
    static int clics;
    static POINT lieu;
    POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    if (!g_nb_docs) return DefWindowProcW(f, m, w, l); /* fenetre en cours de creation */
    switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(f, &ps);
            dessiner(dc);
            EndPaint(f, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SIZE: redessiner(); return 0;
        case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = (POINT){dp(560), dp(380)}; return 0;
        case WM_DPICHANGED: {
            RECT *r = (RECT *)l;
            g_dpi = HIWORD(w);
            dessin_polices(g_zoom);
            SetWindowPos(f, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            redessiner();
            return 0;
        }
        case WM_SETFOCUS: redessiner(); return 0;
        case WM_KILLFOCUS: DestroyCaret(); g_caret_h = 0; g_nb_props = 0; redessiner(); return 0;
        case WM_ACTIVATE: if (LOWORD(w) != WA_INACTIVE) PostMessageW(f, WM_APP + 50, 0, 0); break;
        case WM_APP + 50: docs_relire(); return 0;

        case WM_KEYDOWN: if (touche((int)w)) return 0; break;
        case WM_SYSKEYDOWN: if (w != VK_F4 && w != VK_MENU && touche((int)w)) return 0; break;
        case WM_CHAR: caractere((wchar_t)w); return 0;
        case WM_SYSCHAR: {
            static const wchar_t LETTRES[NB_MENUS + 1] = L"feapi";
            const wchar_t *c = wcschr(LETTRES, plat((wchar_t)w));
            if (w == VK_RETURN) return 0;
            if (c && *c) { executer(K_MENU, (int)(c - LETTRES)); return 0; }
            break;
        }

        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
            DWORD t = GetMessageTime();
            BOOL suite = t - dernier_clic <= GetDoubleClickTime() && abs(p.x - lieu.x) < 5 && abs(p.y - lieu.y) < 5;
            clics = suite && clics < 3 ? clics + 1 : 1;
            dernier_clic = t;
            lieu = p;
            SetFocus(f);
            appuyer(p, clics);
            return 0;
        }
        case WM_LBUTTONUP: if (g_tire.quoi) { g_tire.quoi = T_RIEN; ReleaseCapture(); survoler(p); redessiner(); } return 0;
        case WM_CAPTURECHANGED: g_tire.quoi = T_RIEN; return 0;
        case WM_MBUTTONDOWN: { const Zone *z = zone_sous(p); if (z && (z->commande == K_ONGLET || z->commande == K_FERMER_ONGLET)) doc_fermer(z->valeur); return 0; }
        case WM_RBUTTONDOWN: {
            const Zone *z = zone_sous(p);
            SetFocus(f);
            if (z && z->commande == K_BLOC && z->valeur == T_CODE) {
                Pos q = pos_code(p), a, b;
                texte_bornes(&doc()->t, &a, &b);
                g_foyer = F_CODE;
                fermer_suggestions();
                if (pos_comparer(q, a) < 0 || pos_comparer(q, b) > 0) texte_placer(&doc()->t, q, 0);
                redessiner();
                UpdateWindow(f);
                menu_code(p);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, f, 0};
            TrackMouseEvent(&t);
            if (g_tire.quoi) tirer(p); else survoler(p);
            return 0;
        }
        case WM_MOUSELEAVE: g_souris = (POINT){-1, -1}; g_chaude_c = g_chaude_v = 0; g_bulle = FALSE; KillTimer(f, M_BULLE); redessiner(); return 0;
        case WM_MOUSEWHEEL: ScreenToClient(f, &p); molette(GET_WHEEL_DELTA_WPARAM(w), p, FALSE); return 0;
        case WM_MOUSEHWHEEL: ScreenToClient(f, &p); molette(GET_WHEEL_DELTA_WPARAM(w), p, TRUE); return 0;
        case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT && curseur_souris()) return TRUE; break;

        case WM_TIMER:
            if (w == M_VERIFIER) verifier_maintenant();
            if (w == M_AVIS) { KillTimer(f, M_AVIS); g_avis[0] = 0; redessiner(); }
            if (w == M_BULLE) { KillTimer(f, M_BULLE); g_bulle = TRUE; redessiner(); }
            return 0;
        case WM_SORTIE: InterlockedDecrement(&g_sorties_en_attente); sortie_recevoir((wchar_t *)l); free((void *)l); return 0;
        case WM_TERMINE: termine((DWORD)w); return 0;
        case WM_FAUTES: fautes_recevoir((unsigned)w, (wchar_t *)l); return 0;
        case WM_MAJ:
            if (w == 3) g_a_installer = TRUE;
            if (w == 1) avis(K_VOIR_VERSION, L"Télécharger", L"Easy Language %s est disponible.", (wchar_t *)l);
            else if (w == 3) avis(K_INSTALLER, L"Redémarrer", L"Easy Language %s est prêt. Il s'installera quand vous fermerez l'éditeur.", (wchar_t *)l);
            else avis(0, NULL, w ? L"Impossible de vérifier : pas de connexion ?" : L"Vous avez la dernière version.");
            free((void *)l);
            return 0;

        case WM_DROPFILES: {
            wchar_t chemin[MAX_PATH];
            for (UINT i = 0, n = DragQueryFileW((HDROP)w, 0xFFFFFFFF, NULL, 0); i < n; i++) {
                if (!DragQueryFileW((HDROP)w, i, chemin, MAX_PATH)) continue;
                DWORD a = GetFileAttributesW(chemin);
                if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) { g_cote = TRUE; arbre_choisir(chemin); redessiner(); }
                else doc_ouvrir(chemin, FALSE);
            }
            DragFinish((HDROP)w);
            return 0;
        }
        case WM_COPYDATA: { /* un .elg ouvert alors que l'editeur tourne deja */
            const COPYDATASTRUCT *c = (COPYDATASTRUCT *)l;
            wchar_t chemin[MAX_PATH];
            if (c->dwData != 1 || c->cbData >= sizeof(chemin) || c->cbData % 2) return FALSE;
            memcpy(chemin, c->lpData, c->cbData);
            chemin[c->cbData / 2] = 0;
            if (IsIconic(f)) ShowWindow(f, SW_RESTORE);
            return doc_ouvrir(chemin, FALSE);
        }
        case WM_QUERYENDSESSION: case WM_CLOSE:
            for (int i = 0; i < g_nb_docs; i++) if (!doc_quitter(i)) return 0;
            if (m == WM_QUERYENDSESSION) return TRUE;
            fenetre_garder();
            if (g_a_installer || g_relancer) maj_installer(g_relancer, doc()->chemin);
            DestroyWindow(f);
            return 0;
        case WM_DESTROY: processus_arreter(); PostQuitMessage(0); return 0;
        default: break;
    }
    return DefWindowProcW(f, m, w, l);
}

/* Confie les fichiers a un editeur deja ouvert. */
static BOOL transmettre(int nb, wchar_t **fichiers) {
    HWND autre = nb ? FindWindowW(CLASSE, NULL) : NULL;
    if (!autre) return FALSE;
    for (int i = 0; i < nb; i++) {
        wchar_t chemin[MAX_PATH];
        DWORD n = GetFullPathNameW(fichiers[i], MAX_PATH, chemin, NULL);
        COPYDATASTRUCT c = {1, n * (DWORD)sizeof(wchar_t), chemin};
        DWORD_PTR r = 0;
        if (!n || n >= MAX_PATH || !SendMessageTimeoutW(autre, WM_COPYDATA, 0, (LPARAM)&c, SMTO_ABORTIFHUNG, 3000, &r) || !r) return FALSE;
    }
    SetForegroundWindow(autre);
    return TRUE;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE avant, PWSTR ligne, int montrer) {
    (void)avant; (void)ligne;
    int nb = 0;
    wchar_t **arguments = CommandLineToArgvW(GetCommandLineW(), &nb);
    if (arguments && transmettre(nb - 1, arguments + 1)) return 0;

    journal_ouvrir();
    journaliser(L"Démarrage de l'éditeur " VERSION_LARGE L".");
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    InitCommonControlsEx(&(INITCOMMONCONTROLSEX){sizeof(INITCOMMONCONTROLSEX), ICC_STANDARD_CLASSES});

    g_sombre = reglage_lire(L"Sombre", 1);
    g_cote = reglage_lire(L"Cote", 1);
    g_panneau = reglage_lire(L"Panneau", 1);
    g_zoom = entre(reglage_lire(L"Zoom", 100), 60, 300);
    g_l_cote = reglage_lire(L"LargeurCote", 230);
    g_h_panneau = reglage_lire(L"HauteurPanneau", 210);
    g_maj_auto = reglage_lire(L"MajAuto", 1);
    recents_charger();
    biblio_modules(g_modules, sizeof(g_modules));
    texte_charger(&g_sortie, NULL, 0);
    texte_charger(&g_variables, NULL, 0);

    HICON image = LoadIconW(instance, MAKEINTRESOURCEW(IDI_ICONE));
    WNDCLASSW c = {.style = CS_DBLCLKS, .lpfnWndProc = procedure, .hInstance = instance, .lpszClassName = CLASSE, .hIcon = image};
    RegisterClassW(&c);
    g_dpi = (int)dpi_de(NULL);
    RECT ecran;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &ecran, 0);
    int large = entre(dp(1180), 0, ecran.right - ecran.left), haut = entre(dp(780), 0, ecran.bottom - ecran.top);
    g_fenetre = CreateWindowExW(0, CLASSE, NOM_EDITEUR, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, large, haut, NULL, NULL, instance, NULL);
    if (!g_fenetre) { journaliser(L"Fenêtre impossible (code %lu)", (unsigned long)GetLastError()); return 1; }
    g_dpi = (int)dpi_de(g_fenetre);
    dessin_polices(g_zoom);
    teinter();
    DragAcceptFiles(g_fenetre, TRUE);
    doc_nouveau(L"sans titre.elg");
    disposer();

    int l = reglage_lire(L"L", 0), h = reglage_lire(L"H", 0);
    WINDOWPLACEMENT w = {.length = sizeof(w)};
    GetWindowPlacement(g_fenetre, &w);
    if (l > 200 && h > 200) w.rcNormalPosition = rc(reglage_lire(L"X", 0), reglage_lire(L"Y", 0), l, h);
    else w.rcNormalPosition = rc((ecran.right - ecran.left - large) / 2, (ecran.bottom - ecran.top - haut) / 2, large, haut);
    w.showCmd = montrer == SW_SHOWNORMAL || montrer == SW_SHOWDEFAULT ? (reglage_lire(L"Agrandie", 0) ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL) : (UINT)montrer;
    SetWindowPlacement(g_fenetre, &w);
    disposer();
    for (int i = 1; i < nb; i++) doc_ouvrir(arguments[i], FALSE);
    LocalFree(arguments);
    UpdateWindow(g_fenetre);
    if (g_maj_auto) maj_chercher(FALSE);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
