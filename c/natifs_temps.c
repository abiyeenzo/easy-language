#include "natifs_temps.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "interpreteur.h"
#include "memoire.h"

static void exiger_horodatage(Valeur v, int ligne, const char *nom_fonction) {
    if (!valeur_est_nombre(v)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "'%s' attend un horodatage (nombre)", nom_fonction);
        interpreteur_erreur(ligne, msg);
    }
}

static struct tm obtenir_tm(Valeur v, int ligne) {
    time_t t = (time_t)(v.type == V_ENTIER ? v.comme.entier : interpreteur_reel_vers_entier(v.comme.reel, ligne));
    struct tm resultat;
    struct tm *p = localtime(&t);
    if (!p) interpreteur_erreur(ligne, "horodatage hors limites");
    resultat = *p;
    return resultat;
}

int natifs_temps_est(const char *nom) {
    static const char *noms[] = {
        "maintenant", "annee", "mois", "jour", "heure", "minute",
        "seconde", "jour_semaine", "formater",
    };
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) {
        if (strcmp(nom, noms[i]) == 0) return 1;
    }
    return 0;
}

Valeur natifs_temps_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (NOM_EST(nom, "maintenant")) {
        if (nb_args != 0) interpreteur_erreur(ligne, "'maintenant' n'attend aucun argument");
        return valeur_entier((int64_t)time(NULL));
    }

    if (NOM_EST(nom, "annee")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'annee' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "annee");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_year + 1900);
    }

    if (NOM_EST(nom, "mois")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'mois' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "mois");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_mon + 1);
    }

    if (NOM_EST(nom, "jour")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'jour' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "jour");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_mday);
    }

    if (NOM_EST(nom, "heure")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'heure' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "heure");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_hour);
    }

    if (NOM_EST(nom, "minute")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'minute' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "minute");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_min);
    }

    if (NOM_EST(nom, "seconde")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'seconde' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "seconde");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_sec);
    }

    if (NOM_EST(nom, "jour_semaine")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'jour_semaine' attend 1 argument: horodatage");
        exiger_horodatage(args[0], ligne, "jour_semaine");
        struct tm t = obtenir_tm(args[0], ligne);
        return valeur_entier(t.tm_wday);
    }

    if (NOM_EST(nom, "formater")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'formater' attend 2 arguments: horodatage et motif");
        exiger_horodatage(args[0], ligne, "formater");
        if (args[1].type != V_TEXTE) interpreteur_erreur(ligne, "'formater' attend un motif texte");
        struct tm t = obtenir_tm(args[0], ligne);
        size_t capacite = strlen(args[1].comme.texte) * 32 + 256;
        memoire_exiger_tampon(capacite, ligne);
        char *tampon = memoire_allouer(capacite);
        size_t ecrit = strftime(tampon, capacite, args[1].comme.texte, &t);
        Valeur v = valeur_texte_n(tampon, ecrit);
        free(tampon);
        return v;
    }

    return valeur_rien();
}
