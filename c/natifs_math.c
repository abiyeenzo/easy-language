#include "natifs_math.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "interpreteur.h"

/* xoshiro256** : rand() ne donne que 15 bits sous Windows. */
static uint64_t g_alea[4];

static uint64_t rotation(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

static uint64_t alea_suivant(void) {
    static int pret = 0;
    if (!pret) {
        uint64_t graine = (uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ (uint64_t)(uintptr_t)&graine;
        FILE *f = fopen("/dev/urandom", "rb");
        if (f) {
            uint64_t bruit = 0;
            if (fread(&bruit, sizeof(bruit), 1, f) == 1) graine ^= bruit;
            fclose(f);
        }
        for (int i = 0; i < 4; i++) { /* splitmix64 */
            uint64_t z = (graine += 0x9e3779b97f4a7c15ull);
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
            g_alea[i] = z ^ (z >> 31);
        }
        pret = 1;
    }
    uint64_t resultat = rotation(g_alea[1] * 5, 7) * 9, t = g_alea[1] << 17;
    g_alea[2] ^= g_alea[0];
    g_alea[3] ^= g_alea[1];
    g_alea[1] ^= g_alea[2];
    g_alea[0] ^= g_alea[3];
    g_alea[2] ^= t;
    g_alea[3] = rotation(g_alea[3], 45);
    return resultat;
}

/* Entier entre 0 et maximum compris, sans favoriser les petites valeurs. */
static uint64_t alea_jusqua(uint64_t maximum) {
    if (maximum == UINT64_MAX) return alea_suivant();
    uint64_t n = maximum + 1, rejet = (0 - n) % n, x;
    do x = alea_suivant(); while (x < rejet);
    return x % n;
}

static int64_t vers_entier(Valeur v, int ligne) {
    return v.type == V_ENTIER ? v.comme.entier : interpreteur_reel_vers_entier(v.comme.reel, ligne);
}

static Valeur puissance_entiere(int64_t base, int64_t exposant, int ligne) {
    long long resultat = 1, facteur = base;
    while (exposant > 0) {
        if ((exposant & 1) && __builtin_mul_overflow(resultat, facteur, &resultat)) break;
        exposant >>= 1;
        if (exposant && __builtin_mul_overflow(facteur, facteur, &facteur)) break;
    }
    if (exposant > 0) interpreteur_erreur(ligne, "resultat trop grand pour un entier (utiliser un reel, par exemple puissance(2.0 100))");
    return valeur_entier(resultat);
}

static void exiger_nombre(Valeur v, int ligne, const char *nom_fonction) {
    if (!valeur_est_nombre(v)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "'%s' attend un nombre", nom_fonction);
        interpreteur_erreur(ligne, msg);
    }
}

int natifs_math_est(const char *nom) {
    static const char *noms[] = {
        "racine", "puissance", "sin", "cos", "tan", "abs",
        "plancher", "plafond", "arrondi", "log", "exp",
        "pi", "e", "alea", "alea_entier", "min", "max",
    };
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) {
        if (strcmp(nom, noms[i]) == 0) return 1;
    }
    return 0;
}

Valeur natifs_math_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (strcmp(nom, "racine") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'racine' attend 1 argument");
        exiger_nombre(args[0], ligne, "racine");
        double x = valeur_comme_reel(args[0]);
        if (x < 0) interpreteur_erreur(ligne, "racine() d'un nombre negatif");
        return valeur_reel(sqrt(x));
    }
    if (strcmp(nom, "puissance") == 0) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'puissance' attend 2 arguments");
        exiger_nombre(args[0], ligne, "puissance");
        exiger_nombre(args[1], ligne, "puissance");
        if (args[0].type == V_ENTIER && args[1].type == V_ENTIER && args[1].comme.entier >= 0) {
            return puissance_entiere(args[0].comme.entier, args[1].comme.entier, ligne);
        }
        return valeur_reel(pow(valeur_comme_reel(args[0]), valeur_comme_reel(args[1])));
    }
    if (strcmp(nom, "sin") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'sin' attend 1 argument");
        exiger_nombre(args[0], ligne, "sin");
        return valeur_reel(sin(valeur_comme_reel(args[0])));
    }
    if (strcmp(nom, "cos") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'cos' attend 1 argument");
        exiger_nombre(args[0], ligne, "cos");
        return valeur_reel(cos(valeur_comme_reel(args[0])));
    }
    if (strcmp(nom, "tan") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'tan' attend 1 argument");
        exiger_nombre(args[0], ligne, "tan");
        return valeur_reel(tan(valeur_comme_reel(args[0])));
    }
    if (strcmp(nom, "abs") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'abs' attend 1 argument");
        exiger_nombre(args[0], ligne, "abs");
        if (args[0].type == V_ENTIER) {
            int64_t v = args[0].comme.entier;
            if (v == INT64_MIN) interpreteur_erreur(ligne, "resultat trop grand pour un entier");
            return valeur_entier(v < 0 ? -v : v);
        }
        return valeur_reel(fabs(args[0].comme.reel));
    }
    if (strcmp(nom, "plancher") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'plancher' attend 1 argument");
        exiger_nombre(args[0], ligne, "plancher");
        if (args[0].type == V_ENTIER) return args[0];
        return valeur_entier(interpreteur_reel_vers_entier(floor(args[0].comme.reel), ligne));
    }
    if (strcmp(nom, "plafond") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'plafond' attend 1 argument");
        exiger_nombre(args[0], ligne, "plafond");
        if (args[0].type == V_ENTIER) return args[0];
        return valeur_entier(interpreteur_reel_vers_entier(ceil(args[0].comme.reel), ligne));
    }
    if (strcmp(nom, "arrondi") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'arrondi' attend 1 argument");
        exiger_nombre(args[0], ligne, "arrondi");
        if (args[0].type == V_ENTIER) return args[0];
        return valeur_entier(interpreteur_reel_vers_entier(round(args[0].comme.reel), ligne));
    }
    if (strcmp(nom, "log") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'log' attend 1 argument");
        exiger_nombre(args[0], ligne, "log");
        double x = valeur_comme_reel(args[0]);
        if (x <= 0) interpreteur_erreur(ligne, "log() d'un nombre non positif");
        return valeur_reel(log(x));
    }
    if (strcmp(nom, "exp") == 0) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'exp' attend 1 argument");
        exiger_nombre(args[0], ligne, "exp");
        return valeur_reel(exp(valeur_comme_reel(args[0])));
    }
    if (strcmp(nom, "pi") == 0) {
        if (nb_args != 0) interpreteur_erreur(ligne, "'pi' n'attend aucun argument");
        return valeur_reel(3.14159265358979323846);
    }
    if (strcmp(nom, "e") == 0) {
        if (nb_args != 0) interpreteur_erreur(ligne, "'e' n'attend aucun argument");
        return valeur_reel(2.71828182845904523536);
    }
    if (strcmp(nom, "alea") == 0) {
        if (nb_args != 0) interpreteur_erreur(ligne, "'alea' n'attend aucun argument");
        return valeur_reel((double)(alea_suivant() >> 11) * 0x1.0p-53);
    }
    if (strcmp(nom, "alea_entier") == 0) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'alea_entier' attend 2 arguments");
        exiger_nombre(args[0], ligne, "alea_entier");
        exiger_nombre(args[1], ligne, "alea_entier");
        int64_t a = vers_entier(args[0], ligne);
        int64_t b = vers_entier(args[1], ligne);
        if (b < a) interpreteur_erreur(ligne, "alea_entier(a b) attend a <= b");
        return valeur_entier((int64_t)((uint64_t)a + alea_jusqua((uint64_t)b - (uint64_t)a)));
    }
    if (strcmp(nom, "min") == 0) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'min' attend 2 arguments");
        exiger_nombre(args[0], ligne, "min");
        exiger_nombre(args[1], ligne, "min");
        return valeur_comparer(args[0], args[1]) <= 0 ? args[0] : args[1];
    }
    if (strcmp(nom, "max") == 0) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'max' attend 2 arguments");
        exiger_nombre(args[0], ligne, "max");
        exiger_nombre(args[1], ligne, "max");
        return valeur_comparer(args[0], args[1]) >= 0 ? args[0] : args[1];
    }
    return valeur_rien();
}
