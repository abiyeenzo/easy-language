#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "conseil.h"
#include "analyseur.h"
#include "bibliotheque_index.h"
#include "erreur.h"
#include "installer.h"
#include "interpreteur.h"
#include "lexer.h"
#include "memoire.h"
#include "natifs_son.h"
#include "paquet.h"
#include "util.h"

#define VERSION "1.2.6"

static void afficher_aide(const char *programme) {
    printf("Easy Language %s : interpreteur en ligne de commande.\n\n", VERSION);
    printf("Usage :\n");
    printf("  %s <fichier.elg> [...]  execute un script (la suite va dans arguments())\n", programme);
    printf("  %s --protege <fichier>  sans acces aux fichiers ni a Internet\n", programme);
    printf("  %s construire <fichier> [sortie] [--protege]\n", programme);
    printf("                          cree un programme a partager\n");
    printf("  %s installer [module]      ajoute un module dans modules/\n", programme);
    printf("  %s verifier <fichier>   cherche les fautes sans rien executer\n", programme);
    printf("  %s --console            console interactive\n", programme);
    printf("  %s --version, -v        affiche la version\n", programme);
    printf("  %s --aide, -h, --help   affiche cette aide\n", programme);
    printf("  %s --aide modules       liste les modules de la bibliotheque standard\n", programme);
    printf("\n");
    printf("Documentation complete : https://github.com/abiyeenzo/easy-language\n");
}

static void afficher_modules(void) {
    printf("Bibliotheque standard (importe <nom>, sans chemin) :\n\n");
    for (int i = 0; i < BIBLIOTHEQUE_INDEX_COMPTE; i++) {
        printf("  %-8s %s\n", BIBLIOTHEQUE_INDEX[i].nom, BIBLIOTHEQUE_INDEX[i].description);
    }
    printf("\nExemple :\n  importe math\n  affiche math.racine(16)\n");
    printf("\nPour importer votre propre fichier .elg (au lieu de la bibliotheque\n");
    printf("standard), utilisez un chemin entre guillemets : importe \"chemin.elg\"\n");
}

/* Vrai si la saisie attend une suite : bloc ouvert par ':' ou parenthese. */
static int saisie_incomplete(const char *s) {
    int ouverts = 0;
    char dernier = '\0';
    for (; *s; s++) {
        if (*s == '"' || *s == '\'') {
            char guillemet = *s;
            for (s++; *s && *s != guillemet && *s != '\n'; s++) if (*s == '\\' && s[1]) s++;
            if (!*s) return 0;
        } else if (*s == '#') {
            while (s[1] && s[1] != '\n') s++;
            continue;
        } else if (strchr("([{", *s)) {
            ouverts++;
        } else if (strchr(")]}", *s)) {
            ouverts--;
        }
        if (!isspace((unsigned char)*s)) dernier = *s;
    }
    return ouverts > 0 || dernier == ':';
}

static void console(void) {
    Environnement *globales = interpreteur_initialiser();
    interpreteur_definir_dossier(".");
    printf("Easy Language %s. Tapez 'quitter' pour sortir.\n", VERSION);
    for (;;) {
        printf(">>> ");
        fflush(stdout);
        char *saisie = lire_ligne_entree();
        if (!saisie) { printf("\n"); return; }
        if (strcmp(saisie, "quitter") == 0) return;
        /* un bloc se termine par une ligne vide */
        int bloc = 0;
        while (bloc || saisie_incomplete(saisie)) {
            size_t n = strlen(saisie);
            if (n > 0 && saisie[strspn(saisie, " ")] != '\0' && strrchr(saisie, ':') && !bloc) {
                const char *p = saisie + n;
                while (p > saisie && isspace((unsigned char)p[-1])) p--;
                bloc = p[-1] == ':';
            }
            printf("... ");
            fflush(stdout);
            char *suite = lire_ligne_entree();
            if (!suite) break;
            int vide = suite[strspn(suite, " ")] == '\0';
            size_t m = strlen(suite);
            saisie = memoire_reallouer(saisie, n + m + 2);
            saisie[n] = '\n';
            memcpy(saisie + n + 1, suite, m + 1);
            free(suite);
            if (vide) break;
        }
        interpreteur_executer_interactif(saisie, globales);
    }
}

static int executer(const char *nom, char *source, const char *dossier, int nb, char **arguments) {
    Environnement *globales = interpreteur_initialiser();
    interpreteur_definir_arguments(nb, arguments);
    g_source = source_creer(nom, source, 0);
    Noeud *programme = analyseur_analyser(lexer_tokeniser(source));
    interpreteur_definir_dossier(dossier);
    interpreteur_executer(programme, globales);
    natifs_son_finir();
    return 0;
}

static int construire(int argc, char **argv) {
    const char *script = NULL, *sortie = NULL;
    int protege = 0;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--protege") == 0) protege = 1;
        else if (!script) script = argv[i];
        else if (!sortie) sortie = argv[i];
        else script = "";
    }
    size_t n = script ? strlen(script) : 0;
    if (n < 5 || strcmp(script + n - 4, ".elg") != 0) {
        fprintf(stderr, "Usage: %s construire <fichier.elg> [sortie] [--protege]\n", argv[0]);
        return 1;
    }
    char defaut[4096];
#ifdef _WIN32
    snprintf(defaut, sizeof(defaut), "%.*s.exe", (int)(n - 4 < 4000 ? n - 4 : 4000), script);
#else
    snprintf(defaut, sizeof(defaut), "%.*s", (int)(n - 4 < 4000 ? n - 4 : 4000), script);
#endif
    if (!sortie) sortie = defaut;
    n = strlen(sortie);
    if (n > 4 && strcmp(sortie + n - 4, ".elg") == 0) {
        fprintf(stderr, "Erreur: la sortie ne peut pas etre un fichier .elg\n");
        return 1;
    }
    interpreteur_initialiser();
    paquet_construire(script, sortie, protege);
    return 0;
}

static void dire_faute(int ligne, const char *message, const char *conseil) {
    printf("Ligne %d : %s\n", ligne, message);
    if (conseil) printf("    Essayez plutot : %s\n", conseil);
}

static void dire_faute_editeur(int ligne, const char *message, const char *conseil) {
    printf("%d\t%s\t%s\n", ligne, message, conseil ? conseil : "");
}

/* verifier fichier.elg ; "verifier -" sert aux editeurs : programme sur
   l'entree standard, une faute par ligne (ligne, message, correction). */
static int verifier(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s verifier programme.elg\n", argv[0]);
        return 1;
    }
    pile_initialiser();
    if (strcmp(argv[2], "-") != 0) {
        int fautes = conseil_verifier(lire_fichier(argv[2]), dire_faute);
        if (!fautes) printf("Aucune faute d'ecriture.\n");
        return fautes > 0;
    }
    size_t n = 0, cap = 65536;
    char *source = memoire_allouer(cap);
    for (size_t lu; (lu = fread(source + n, 1, cap - n - 1, stdin)) > 0;) {
        n += lu;
        if (cap - n < 2) source = memoire_reallouer(source, cap *= 2);
        if (cap > (size_t)64 << 20) return 1;
    }
    source[n] = '\0';
    return conseil_verifier(source, dire_faute_editeur) > 0;
}

int main(int argc, char **argv) {
    util_preparer_console(&argc, &argv);
    if (paquet_charger()) {
        if (paquet_protege()) interpreteur_proteger();
        return executer(paquet_nom() + 2, paquet_lire(paquet_nom()), ".", argc - 1, argv + 1);
    }
    if (argc == 1) {
        afficher_aide(argv[0]);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0)) {
        printf("Easy Language %s (C)\n", VERSION);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "--aide") == 0 || strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        afficher_aide(argv[0]);
        return 0;
    }
    if ((argc == 3 && strcmp(argv[1], "--aide") == 0 && strcmp(argv[2], "modules") == 0) ||
        (argc == 2 && strcmp(argv[1], "--modules") == 0)) {
        afficher_modules();
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--console") == 0) {
        console();
        return 0;
    }
    if (strcmp(argv[1], "construire") == 0) return construire(argc, argv);
    if (strcmp(argv[1], "verifier") == 0 && argc > 2) return verifier(argc, argv);
    if (strcmp(argv[1], "installer") == 0) return installer(argc, argv);
    int debut = 1;
    if (strcmp(argv[1], "--protege") == 0 && argc > 2) {
        interpreteur_proteger();
        debut = 2;
    }
    if (strncmp(argv[debut], "--", 2) == 0) {
        fprintf(stderr, "Option inconnue: %s\n", argv[debut]);
        fprintf(stderr, "Usage: %s <fichier.elg>\n", argv[0]);
        fprintf(stderr, "       %s --aide\n", argv[0]);
        return 1;
    }

    char *source = lire_fichier(argv[debut]);
    char dossier[4096];
    obtenir_dossier(dossier, sizeof(dossier), argv[debut]);
    return executer(argv[debut], source, dossier, argc - debut - 1, argv + debut + 1);
}
