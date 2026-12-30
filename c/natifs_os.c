#include "natifs_os.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "interpreteur.h"
#include "memoire.h"
#include "util.h"

int natifs_os_est(const char *nom) {
    static const char *noms[] = {
        "fichier_existe", "lire_fichier", "ecrire_fichier", "ajouter_fichier",
        "supprimer_fichier", "repertoire_courant", "variable_environnement",
        "horodatage", "dormir", "remplacer_fichier",
    };
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) {
        if (strcmp(nom, noms[i]) == 0) return 1;
    }
    return 0;
}

static void exiger_texte(Valeur v, int ligne, const char *nom_fonction) {
    if (v.type != V_TEXTE) {
        char msg[128];
        snprintf(msg, sizeof(msg), "'%s' attend du texte", nom_fonction);
        interpreteur_erreur(ligne, msg);
    }
}

/* Ecrit a cote puis renomme : une coupure laisse l'ancien fichier intact.
   Sous Linux, un lien et les droits du fichier sont gardes. */
static int remplacer_fichier(const char *chemin, const char *contenu) {
#ifdef _WIN32
    const char *cible = chemin;
    size_t n = strlen(cible);
    char *provisoire = memoire_allouer(n + 5);
    memcpy(provisoire, cible, n);
    memcpy(provisoire + n, ".tmp", 5);
    FILE *f = ouvrir_fichier(provisoire, "wb");
#else
    char *reel = realpath(chemin, NULL);
    const char *cible = reel ? reel : chemin;
    size_t n = strlen(cible);
    char *provisoire = memoire_allouer(n + 8);
    memcpy(provisoire, cible, n);
    memcpy(provisoire + n, ".XXXXXX", 8);
    struct stat ancien;
    mode_t droits;
    if (stat(cible, &ancien) == 0) {
        droits = ancien.st_mode & 0777;
    } else {
        mode_t masque = umask(0);
        umask(masque);
        droits = 0666 & ~masque;
    }
    int fd = mkstemp(provisoire);
    FILE *f = fd >= 0 ? fdopen(fd, "wb") : NULL;
#endif
    int ok = f != NULL;
    if (f) {
        size_t longueur = strlen(contenu);
        ok = fwrite(contenu, 1, longueur, f) == longueur && fflush(f) == 0;
#ifdef _WIN32
        ok = ok && _commit(_fileno(f)) == 0;
#else
        ok = ok && fchmod(fd, droits) == 0 && fsync(fd) == 0;
#endif
        ok = (fclose(f) == 0) && ok;
        ok = ok && deplacer_fichier(provisoire, cible);
        if (!ok) supprimer_fichier(provisoire);
    }
    free(provisoire);
#ifndef _WIN32
    free(reel);
#endif
    return ok;
}

Valeur natifs_os_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (strcmp(nom, "fichier_existe") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'fichier_existe' attend 1 argument");
        exiger_texte(args[0], ligne, "fichier_existe");
        FILE *f = ouvrir_fichier(args[0].comme.texte, "rb");
        if (!f) return valeur_booleen(0);
        fclose(f);
        return valeur_booleen(1);
    }

    if (strcmp(nom, "lire_fichier") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'lire_fichier' attend 1 argument");
        exiger_texte(args[0], ligne, "lire_fichier");
        size_t taille;
        char *contenu = lire_fichier_complet(args[0].comme.texte, &taille);
        if (!contenu) {
            if (errno == EISDIR) interpreteur_erreur(ligne, "'lire_fichier' attend un fichier, pas un dossier");
            return valeur_rien(); /* fichier absent: cas normal, pas une erreur de programme */
        }
        if (strlen(contenu) != taille) {
            free(contenu);
            interpreteur_erreur(ligne, "'lire_fichier' ne lit que des fichiers texte (celui-ci est binaire)");
        }
        Valeur v = valeur_texte_n(contenu, taille);
        free(contenu);
        return v;
    }

    if (strcmp(nom, "ecrire_fichier") == 0 || strcmp(nom, "ajouter_fichier") == 0) {
        int ajout = strcmp(nom, "ajouter_fichier") == 0;
        if (nb_args != 2) interpreteur_erreur(ligne, "'ecrire_fichier' et 'ajouter_fichier' attendent 2 arguments: chemin et contenu");
        exiger_texte(args[0], ligne, nom);
        char *contenu = valeur_formater(args[1]);
        FILE *f = ouvrir_fichier(args[0].comme.texte, ajout ? "ab" : "wb");
        if (!f) { free(contenu); return valeur_booleen(0); }
        size_t longueur = strlen(contenu);
        size_t ecrit = fwrite(contenu, 1, longueur, f);
        int complet = fclose(f) == 0 && ecrit == longueur;
        free(contenu);
        return valeur_booleen(complet);
    }

    if (strcmp(nom, "remplacer_fichier") == 0) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'remplacer_fichier' attend 2 arguments: chemin et contenu");
        exiger_texte(args[0], ligne, nom);
        exiger_texte(args[1], ligne, nom);
        return valeur_booleen(remplacer_fichier(args[0].comme.texte, args[1].comme.texte));
    }

    if (strcmp(nom, "supprimer_fichier") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'supprimer_fichier' attend 1 argument");
        exiger_texte(args[0], ligne, "supprimer_fichier");
        return valeur_booleen(supprimer_fichier(args[0].comme.texte));
    }

    if (strcmp(nom, "repertoire_courant") == 0) {
        if (nb_args != 0) interpreteur_erreur(ligne, "'repertoire_courant' n'attend aucun argument");
#ifdef _WIN32
        wchar_t large[4096];
        if (!_wgetcwd(large, 4096)) return valeur_texte(".");
        char *tampon = large_vers_utf8(large);
        Valeur v = valeur_texte(tampon);
        free(tampon);
        return v;
#else
        char tampon[4096];
        if (!getcwd(tampon, sizeof(tampon))) return valeur_texte(".");
        return valeur_texte(tampon);
#endif
    }

    if (strcmp(nom, "variable_environnement") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'variable_environnement' attend 1 argument");
        exiger_texte(args[0], ligne, "variable_environnement");
#ifdef _WIN32
        wchar_t *cle = utf8_vers_large(args[0].comme.texte);
        const wchar_t *large = _wgetenv(cle);
        free(cle);
        if (!large) return valeur_rien();
        char *contenu = large_vers_utf8(large);
        Valeur v = valeur_texte(contenu);
        free(contenu);
        return v;
#else
        const char *v = getenv(args[0].comme.texte);
        return v ? valeur_texte(v) : valeur_rien();
#endif
    }

    if (strcmp(nom, "horodatage") == 0) {
        if (nb_args != 0) interpreteur_erreur(ligne, "'horodatage' n'attend aucun argument");
        return valeur_entier((int64_t)time(NULL));
    }

    if (strcmp(nom, "dormir") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'dormir' attend 1 argument");
        if (!valeur_est_nombre(args[0])) interpreteur_erreur(ligne, "'dormir' attend un nombre de secondes");
        double secondes = valeur_comme_reel(args[0]);
        if (!(secondes > 0)) return valeur_rien();
        if (secondes > 4e6) secondes = 4e6; /* environ 46 jours, limite de Sleep */
        fflush(stdout);
#ifdef _WIN32
        Sleep((DWORD)(secondes * 1000.0));
#else
        struct timespec reste = { (time_t)secondes, (long)((secondes - floor(secondes)) * 1e9) };
        while (nanosleep(&reste, &reste) != 0 && errno == EINTR) {}
#endif
        return valeur_rien();
    }

    return valeur_rien();
}
