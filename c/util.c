#include "util.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "memoire.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#ifdef _WIN32
wchar_t *utf8_vers_large(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *large = memoire_allouer(sizeof(wchar_t) * (size_t)(n + 1));
    large[0] = 0;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, large, n);
    return large;
}

char *large_vers_utf8(const wchar_t *s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
    char *utf8 = memoire_allouer((size_t)n + 1);
    utf8[0] = '\0';
    WideCharToMultiByte(CP_UTF8, 0, s, -1, utf8, n, NULL, NULL);
    return utf8;
}

static UINT g_page_console;
static void retablir_console(void) { SetConsoleOutputCP(g_page_console); }

void util_preparer_console(int *argc, char ***argv) {
    g_page_console = GetConsoleOutputCP();
    if (g_page_console) {
        SetConsoleOutputCP(CP_UTF8);
        atexit(retablir_console);
    }
    int n;
    wchar_t **larges = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!larges) return;
    char **textes = memoire_allouer(sizeof(char *) * (size_t)(n + 1));
    for (int i = 0; i < n; i++) textes[i] = large_vers_utf8(larges[i]);
    textes[n] = NULL;
    LocalFree(larges);
    *argc = n;
    *argv = textes;
}

FILE *ouvrir_fichier(const char *chemin, const char *mode) {
    wchar_t *large = utf8_vers_large(chemin), *mode_large = utf8_vers_large(mode);
    FILE *f = _wfopen(large, mode_large);
    int erreur = errno;
    free(large);
    free(mode_large);
    errno = erreur;
    return f;
}
#else
void util_preparer_console(int *argc, char ***argv) { (void)argc; (void)argv; }
FILE *ouvrir_fichier(const char *chemin, const char *mode) { return fopen(chemin, mode); }
#endif

char *lire_fichier_complet(const char *chemin, size_t *taille) {
    FILE *f = ouvrir_fichier(chemin, "rb");
    if (!f) return NULL;
    size_t capacite = 4096, lu = 0, n;
    char *contenu = memoire_allouer(capacite);
    errno = 0;
    while ((n = fread(contenu + lu, 1, capacite - lu - 1, f)) > 0) {
        lu += n;
        if (capacite - lu < 2) contenu = memoire_reallouer(contenu, capacite *= 2);
    }
    int erreur = ferror(f) ? (errno ? errno : EIO) : 0;
    fclose(f);
    if (erreur) {
        free(contenu);
        errno = erreur;
        return NULL;
    }
    contenu[lu] = '\0';
    if (taille) *taille = lu;
    return contenu;
}

char *lire_fichier(const char *chemin) {
    size_t taille;
    char *contenu = lire_fichier_complet(chemin, &taille);
    if (!contenu) {
        fprintf(stderr, "Erreur: impossible de lire le fichier '%s'\n", chemin);
        exit(1);
    }
    if (strlen(contenu) != taille) {
        fprintf(stderr, "Erreur: '%s' n'est pas un fichier texte UTF-8\n", chemin);
        exit(1);
    }
    return contenu;
}

#ifdef _WIN32
/* fgets perd les caracteres accentues tapes dans une console en UTF-8. */
static char *lire_ligne_console(HANDLE entree) {
    size_t capacite = 256, n = 0;
    wchar_t *ligne = memoire_allouer(sizeof(wchar_t) * capacite);
    for (;;) {
        DWORD lu = 0;
        if (!ReadConsoleW(entree, ligne + n, (DWORD)(capacite - n - 1), &lu, NULL) || lu == 0) break;
        n += lu;
        if (ligne[n - 1] == L'\n') break;
        if (capacite - n < 2) ligne = memoire_reallouer(ligne, sizeof(wchar_t) * (capacite *= 2));
    }
    if (n == 0 || ligne[0] == 26) { free(ligne); return NULL; } /* Ctrl+Z */
    while (n > 0 && (ligne[n - 1] == L'\n' || ligne[n - 1] == L'\r')) n--;
    ligne[n] = 0;
    char *texte = large_vers_utf8(ligne);
    free(ligne);
    return texte;
}
#endif

char *lire_ligne_entree(void) {
#ifdef _WIN32
    DWORD mode;
    HANDLE entree = GetStdHandle(STD_INPUT_HANDLE);
    if (GetConsoleMode(entree, &mode)) return lire_ligne_console(entree);
#endif
    size_t capacite = 256, n = 0;
    char *ligne = memoire_allouer(capacite);
    int c;
    while ((c = getchar()) != EOF && c != '\n') {
        if (n + 1 >= capacite) ligne = memoire_reallouer(ligne, capacite *= 2);
        ligne[n++] = (char)c;
    }
    if (c == EOF && n == 0) { free(ligne); return NULL; }
    if (n > 0 && ligne[n - 1] == '\r') n--;
    ligne[n] = '\0';
    return ligne;
}

void obtenir_dossier(char *dehors, size_t taille, const char *chemin) {
    const char *sep1 = strrchr(chemin, '/');
    const char *sep2 = strrchr(chemin, '\\');
    const char *sep = (sep2 && (!sep1 || sep2 > sep1)) ? sep2 : sep1;
    if (!sep) { snprintf(dehors, taille, "."); return; }
    size_t longueur = (size_t)(sep - chemin);
    if (longueur >= taille) longueur = taille - 1;
    memcpy(dehors, chemin, longueur);
    dehors[longueur] = '\0';
}

int obtenir_executable(char *dehors, size_t taille) {
#ifdef _WIN32
    wchar_t large[4096];
    DWORD lu = GetModuleFileNameW(NULL, large, 4096);
    if (lu == 0 || lu >= 4096) return 0;
    char *chemin = large_vers_utf8(large);
    int n = snprintf(dehors, taille, "%s", chemin);
    free(chemin);
    return n > 0 && (size_t)n < taille;
#elif defined(__APPLE__)
    char brut[4096], reel[4096];
    uint32_t n = sizeof(brut);
    if (_NSGetExecutablePath(brut, &n) != 0) return 0;
    snprintf(dehors, taille, "%s", realpath(brut, reel) ? reel : brut);
    return 1;
#else
    ssize_t lu = readlink("/proc/self/exe", dehors, taille - 1);
    if (lu <= 0) return 0;
    dehors[lu] = '\0';
    return 1;
#endif
}

void obtenir_dossier_executable(char *dehors, size_t taille) {
    char chemin[4096];
    if (obtenir_executable(chemin, sizeof(chemin))) obtenir_dossier(dehors, taille, chemin);
    else snprintf(dehors, taille, ".");
}

int supprimer_fichier(const char *chemin) {
#ifdef _WIN32
    wchar_t *large = utf8_vers_large(chemin);
    int ok = _wremove(large) == 0;
    free(large);
    return ok;
#else
    return remove(chemin) == 0;
#endif
}

int deplacer_fichier(const char *source, const char *destination) {
#ifdef _WIN32
    wchar_t *a = utf8_vers_large(source), *b = utf8_vers_large(destination);
    int ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    free(a);
    free(b);
    return ok;
#else
    return rename(source, destination) == 0;
#endif
}

char **decouper_lignes(const char *source, int *nb_dehors) {
    int capacite = 64;
    char **lignes = memoire_allouer(sizeof(char *) * (size_t)capacite);
    int compte = 0;

    const char *debut = source;
    const char *p = source;
    for (;;) {
        if (*p == '\n' || *p == '\0') {
            int longueur = (int)(p - debut);
            if (longueur > 0 && debut[longueur - 1] == '\r') longueur--;
            char *l = memoire_allouer((size_t)longueur + 1);
            memcpy(l, debut, (size_t)longueur);
            l[longueur] = '\0';
            if (compte >= capacite) { capacite *= 2; lignes = memoire_reallouer(lignes, sizeof(char *) * (size_t)capacite); }
            lignes[compte++] = l;
            if (*p == '\0') break;
            debut = p + 1;
        }
        p++;
    }
    *nb_dehors = compte;
    return lignes;
}
