#include "erreur.h"
#include "conseil.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <sys/resource.h>
#endif

#include "memoire.h"

Source *g_source = NULL;
Appel *g_appels = NULL;
Essai *g_essai = NULL;
int g_ligne = 0;

char *g_pile_base = NULL;
size_t g_pile_limite = (size_t)4 << 20;

#define PILE_SOUHAITEE ((size_t)64 << 20)
#define PILE_MARGE ((size_t)512 << 10)
#define APPELS_AFFICHES 8

Source *source_creer(const char *chemin, const char *texte, int systeme) {
    Source *s = memoire_allouer(sizeof(Source));
    s->chemin = memoire_dupliquer(chemin);
    s->texte = texte;
    s->systeme = systeme;
    return s;
}

void pile_initialiser(void) {
    g_pile_base = (char *)__builtin_frame_address(0);
#if defined(__EMSCRIPTEN__)
    g_pile_limite = (size_t)256 << 10; /* celle du navigateur deborderait avant */
#elif defined(_WIN32)
    g_pile_limite = PILE_SOUHAITEE - PILE_MARGE; /* reservee par l'option --stack du Makefile */
#else
    struct rlimit r;
    if (getrlimit(RLIMIT_STACK, &r) != 0) return;
#ifdef __linux__
    /* sous Linux la pile principale grandit a la demande jusqu'a la limite courante */
    if (r.rlim_cur != RLIM_INFINITY && r.rlim_cur < PILE_SOUHAITEE) {
        struct rlimit voulue = r;
        voulue.rlim_cur = r.rlim_max == RLIM_INFINITY || r.rlim_max > PILE_SOUHAITEE ? PILE_SOUHAITEE : r.rlim_max;
        if (setrlimit(RLIMIT_STACK, &voulue) == 0) r = voulue;
    }
#endif
    size_t pile = r.rlim_cur == RLIM_INFINITY || r.rlim_cur > PILE_SOUHAITEE ? PILE_SOUHAITEE : (size_t)r.rlim_cur;
    g_pile_limite = pile > 2 * PILE_MARGE ? pile - PILE_MARGE : pile / 2;
#endif
}

void pile_epuisee(int ligne) {
    erreur_lever(ligne, "trop d'appels ou d'expressions imbriques (recursion infinie ?)");
}

/* Derniere erreur d'ecriture, pour ne conseiller que sur celle-la. */
static Source *g_ecriture_source;
static int g_ecriture_ligne;

static void citer_ligne(Source *source, int ligne) {
    int ecriture = g_ecriture_ligne == ligne && g_ecriture_source == source;
    g_ecriture_ligne = 0;
    const char *p = source->texte;
    if (!p || ligne < 1) return;
    for (int i = 1; i < ligne; i++) {
        p = strchr(p, '\n');
        if (!p) return;
        p++;
    }
    while (*p == ' ') p++;
    int n = (int)strcspn(p, "\r\n");
    if (n > 0 && n <= 200) fprintf(stderr, "    %d | %.*s\n", ligne, n, p);
    char *conseil = ecriture ? conseil_ligne(p, (size_t)n) : NULL;
    if (conseil) fprintf(stderr, "Essayez plutot :\n    %d | %s\n", ligne, conseil);
    free(conseil);
}

void erreur_afficher(int ligne, const char *msg) {
    fflush(stdout);
    Source *source = g_source;
    Appel *appel = g_appels;
    while (source && source->systeme && appel) {
        ligne = appel->ligne;
        source = appel->source;
        appel = appel->precedent;
    }

    Source *principale = source;
    for (Appel *a = appel; a; a = a->precedent) principale = a->source;

    if (source && source != principale) fprintf(stderr, "Erreur ligne %d de '%s': %s\n", ligne, source->chemin, msg);
    else if (ligne > 0) fprintf(stderr, "Erreur ligne %d: %s\n", ligne, msg);
    else fprintf(stderr, "Erreur: %s\n", msg);
    if (source) citer_ligne(source, ligne);

    int n = 0;
    for (Appel *a = appel; a; a = a->precedent, n++) {
        if (n == APPELS_AFFICHES) { fprintf(stderr, "  ...\n"); break; }
        if (a->nom) fprintf(stderr, "  dans '%s', appelee ligne %d\n", a->nom, a->ligne);
        else fprintf(stderr, "  importe ligne %d\n", a->ligne);
    }
}

void erreur_lever(int ligne, const char *msg) {
    if (ligne <= 0) ligne = g_ligne;
    if (g_essai) {
        Essai *e = g_essai;
        e->message = memoire_dupliquer(msg);
        e->ligne = ligne;
        longjmp(e->saut, 1);
    }
    erreur_afficher(ligne, msg);
    exit(1);
}

void erreur_ecriture(int ligne, const char *msg) {
    g_ecriture_source = g_source;
    g_ecriture_ligne = ligne;
    erreur_lever(ligne, msg);
}

void erreur_ecriture_f(int ligne, const char *format, ...) {
    char msg[512];
    va_list args;
    va_start(args, format);
    vsnprintf(msg, sizeof(msg), format, args);
    va_end(args);
    erreur_ecriture(ligne, msg);
}

void erreur_levee_f(int ligne, const char *format, ...) {
    char msg[512];
    va_list args;
    va_start(args, format);
    vsnprintf(msg, sizeof(msg), format, args);
    va_end(args);
    erreur_lever(ligne, msg);
}
