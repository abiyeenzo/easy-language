#include "installer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

#include "analyseur.h"
#include "erreur.h"
#include "interpreteur.h"
#include "lexer.h"
#include "memoire.h"
#include "natifs_web.h"
#include "util.h"

#define DEPOT "https://raw.githubusercontent.com/abiyeenzo/easy-language/main/modules/"
#define NOM_MAX 40

static char *telecharger(const char *fichier) {
    const char *depot = getenv("EASYLANG_MODULES"); /* depot prive : une ecole, une equipe */
    char url[1024];
    snprintf(url, sizeof(url), "%.900s%s", depot && *depot ? depot : DEPOT, fichier);
    Valeur adresse = valeur_texte(url);
    Valeur page = natifs_web_appeler("web_lire", &adresse, 1, 0);
    if (strlen(page.comme.texte) != texte_entete(page.comme.texte)->octets) erreur_lever(0, "ce module n'est pas un texte");
    return memoire_dupliquer(page.comme.texte);
}

static int nom_valide(const char *nom) {
    size_t n = strlen(nom);
    return n > 0 && n <= NOM_MAX && nom[0] >= 'a' && nom[0] <= 'z' && strspn(nom, "abcdefghijklmnopqrstuvwxyz0123456789_") == n;
}

static int mot_dans(const char *mot, size_t n, const char *const *liste) {
    for (; *liste; liste++) if (strlen(*liste) == n && !strncmp(mot, *liste, n)) return 1;
    return 0;
}

/* Releve tous les mots, meme dans les textes et les commentaires : mieux
   vaut une question de trop qu'un acces passe sous silence. */
static int acces_du_module(const char *s) {
    static const char *const fichiers[] = {"os", "base", NULL}, *const internet[] = {"web", "reseau", NULL},
        *const sur_images[] = {"charger_image", "enregistrer", NULL};
    int acces = 0, apres_importe = 0, dessin = 0, images = 0, son = 0, chargement = 0;
    while (*s) {
        if (!strncmp(s, "\xC2\xA0", 2)) { s += 2; continue; } /* espace insecable, permis par le langage */
        if (!isalpha((unsigned char)*s) && *s != '_') {
            if (apres_importe && (*s == '"' || *s == '\'')) acces |= ACCES_FICHIERS | ACCES_INTERNET; /* autre module, contenu inconnu */
            if (!isspace((unsigned char)*s)) apres_importe = 0;
            s++;
            continue;
        }
        const char *debut = s;
        while (isalnum((unsigned char)*s) || *s == '_') s++;
        size_t n = (size_t)(s - debut);
        if (apres_importe && mot_dans(debut, n, fichiers)) acces |= ACCES_FICHIERS;
        if (apres_importe && mot_dans(debut, n, internet)) acces |= ACCES_INTERNET;
        dessin |= apres_importe && n == 6 && !strncmp(debut, "dessin", 6);
        son |= apres_importe && n == 3 && !strncmp(debut, "son", 3);
        chargement |= n == 7 && !strncmp(debut, "charger", 7);
        images |= mot_dans(debut, n, sur_images);
        apres_importe = n == 7 && !strncmp(debut, "importe", 7);
        char mot[64];
        if (n < sizeof(mot)) {
            memcpy(mot, debut, n);
            mot[n] = '\0';
            acces |= interpreteur_acces(mot);
        }
    }
    return (dessin && images) || (son && chargement) ? acces | ACCES_FICHIERS : acces;
}

static int confirmer(const char *question) {
    printf("%s (o/n) ", question);
    fflush(stdout);
    char *reponse = lire_ligne_entree();
    return reponse && (reponse[0] == 'o' || reponse[0] == 'O');
}

int installer(int argc, char **argv) {
    interpreteur_initialiser();
    if (argc == 2) {
        printf("Modules disponibles :\n%s\nPour en installer un : easylang installer nom\n", telecharger("liste.txt"));
        return 0;
    }
    const char *nom = argv[2];
    if (argc > 3 || !nom_valide(nom)) {
        fprintf(stderr, "Usage: %s installer <nom>   (lettres minuscules, chiffres et _)\n", argv[0]);
        return 1;
    }
    char fichier[NOM_MAX + 5], chemin[NOM_MAX + 16], provisoire[NOM_MAX + 24];
    snprintf(fichier, sizeof(fichier), "%s.elg", nom);
    snprintf(chemin, sizeof(chemin), "modules/%s", fichier);
    snprintf(provisoire, sizeof(provisoire), "%s.nouveau", chemin);

    char *source = telecharger(fichier);
    g_source = source_creer(fichier, source, 0);
    analyseur_analyser(lexer_tokeniser(source)); /* s'arrete ici si ce n'est pas un programme */

    int acces = acces_du_module(source);
    if (acces) {
        printf("Le module '%s' peut :\n", nom);
        if (acces & ACCES_FICHIERS) printf("  - lire et modifier les fichiers de cet ordinateur\n");
        if (acces & ACCES_INTERNET) printf("  - utiliser le reseau ou Internet\n");
        if (!confirmer("L'installer quand meme ?")) { printf("Rien n'a ete installe.\n"); return 1; }
    }
    char *ancien = lire_fichier_complet(chemin, NULL);
    if (ancien && strcmp(ancien, source) != 0 && !confirmer("Ce module est deja installe et different. Le remplacer ?")) {
        printf("Rien n'a ete change.\n");
        return 1;
    }
    free(ancien);
#ifdef _WIN32
    _mkdir("modules");
#else
    mkdir("modules", 0777);
#endif
    FILE *f = ouvrir_fichier(provisoire, "wb");
    int ok = f && fputs(source, f) >= 0;
    if (f && fclose(f)) ok = 0;
    if (!ok || !deplacer_fichier(provisoire, chemin)) {
        supprimer_fichier(provisoire);
        fprintf(stderr, "Erreur: impossible d'ecrire %s\n", chemin);
        return 1;
    }
    printf("Module installe : %s\nPour l'utiliser, ecrire au debut du programme :\n\n    importe \"%s\"\n", chemin, chemin);
    return 0;
}
