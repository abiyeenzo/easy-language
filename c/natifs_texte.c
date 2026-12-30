#include "natifs_texte.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "interpreteur.h"
#include "memoire.h"
#include "utf8.h"

static void exiger_texte(Valeur v, int ligne, const char *nom_fonction) {
    if (v.type != V_TEXTE) {
        char msg[128];
        snprintf(msg, sizeof(msg), "'%s' attend du texte", nom_fonction);
        interpreteur_erreur(ligne, msg);
    }
}

/* Indice de caractere, ramene entre 0 et maximum. */
static size_t borner(Valeur v, size_t maximum) {
    double d = valeur_comme_reel(v);
    if (!(d > 0)) return 0;
    return d >= (double)maximum ? maximum : (size_t)d;
}

int natifs_texte_est(const char *nom) {
    static const char *noms[] = {
        "decouper", "joindre", "remplacer", "majuscules", "minuscules",
        "rogner", "commence_par", "finit_par", "sous_texte", "inverse",
        "position", "contient_texte",
    };
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) {
        if (strcmp(nom, noms[i]) == 0) return 1;
    }
    return 0;
}

/* Premiere apparition du motif, ou NULL. Une lettre rare est vite trouvee par
   memchr ; si les fausses pistes s'accumulent, strstr garantit un temps
   lineaire. Les deux textes se terminent par un zero. */
static const char *trouver(const char *p, const char *fin, const char *motif, size_t n) {
    for (int essais = 0; essais < 8; essais++) {
        if ((size_t)(fin - p) < n) return NULL;
        p = memchr(p, motif[0], (size_t)(fin - p) - n + 1);
        if (!p || memcmp(p, motif, n) == 0) return p;
        p++;
    }
    return n == 1 ? memchr(p, motif[0], (size_t)(fin - p)) : strstr(p, motif);
}

Valeur natifs_texte_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (NOM_EST(nom, "decouper")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'decouper' attend 2 arguments: texte et separateur");
        exiger_texte(args[0], ligne, "decouper");
        exiger_texte(args[1], ligne, "decouper");
        const char *source = args[0].comme.texte;
        const char *sep = args[1].comme.texte;
        size_t sep_len = strlen(sep);
        Valeur resultat = valeur_liste_vide();
        Valeur (*creer)(const char *, size_t) = texte_est_ascii(source) ? valeur_texte_ascii : valeur_texte_n;
        if (sep_len == 0) interpreteur_erreur(ligne, "'decouper' attend un separateur non vide");
        const char *debut = source, *fin = source + strlen(source), *trouve;
        while ((trouve = trouver(debut, fin, sep, sep_len)) != NULL) {
            liste_ajoute(resultat.comme.liste, creer(debut, (size_t)(trouve - debut)));
            debut = trouve + sep_len;
        }
        liste_ajoute(resultat.comme.liste, creer(debut, (size_t)(fin - debut)));
        return resultat;
    }

    if (NOM_EST(nom, "joindre")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'joindre' attend 2 arguments: liste et separateur");
        if (args[0].type != V_LISTE) interpreteur_erreur(ligne, "'joindre' attend une liste en premier argument");
        exiger_texte(args[1], ligne, "joindre");
        Liste *l = args[0].comme.liste;
        const char *sep = args[1].comme.texte;
        size_t sep_len = strlen(sep);
        size_t taille = 1, ecrit = 0;
        int textes = 1;
        for (int i = 0; i < l->compte && textes; i++) {
            Valeur v = l->elements[i];
            textes = v.type == V_TEXTE;
            if (textes) taille += texte_entete(v.comme.texte)->octets + sep_len;
        }
        if (!textes) {
            Valeur v = valeur_texte_tampon();
            for (int i = 0; i < l->compte; i++) {
                if (i > 0) v = texte_joindre(v, args[1]);
                v = texte_joindre(v, l->elements[i]);
            }
            return v;
        }
        memoire_exiger_tampon(taille, ligne);
        char *resultat = memoire_allouer(taille);
        for (int i = 0; i < l->compte; i++) {
            if (i > 0) { memcpy(resultat + ecrit, sep, sep_len); ecrit += sep_len; }
            const char *partie = l->elements[i].comme.texte;
            size_t n = texte_entete(partie)->octets;
            memcpy(resultat + ecrit, partie, n);
            ecrit += n;
        }
        Valeur v = valeur_texte_n(resultat, ecrit);
        free(resultat);
        return v;
    }

    if (NOM_EST(nom, "remplacer")) {
        if (nb_args != 3) interpreteur_erreur(ligne, "'remplacer' attend 3 arguments: texte, ancien et nouveau");
        exiger_texte(args[0], ligne, "remplacer");
        exiger_texte(args[1], ligne, "remplacer");
        exiger_texte(args[2], ligne, "remplacer");
        const char *source = args[0].comme.texte;
        const char *ancien = args[1].comme.texte;
        const char *nouveau = args[2].comme.texte;
        size_t ancien_len = strlen(ancien);
        if (ancien_len == 0) return valeur_texte(source);

        size_t nouveau_len = strlen(nouveau);
        const char *debut = source, *fin = source + strlen(source), *trouve;
        size_t capacite = (size_t)(fin - source) + nouveau_len + 32, ecrit = 0;
        char *resultat = memoire_allouer(capacite);
        while ((trouve = trouver(debut, fin, ancien, ancien_len)) != NULL) {
            size_t n = (size_t)(trouve - debut), reste = (size_t)(fin - trouve);
            if (ecrit + n + nouveau_len + reste > capacite) {
                capacite = ecrit + n + nouveau_len + reste;
                if (capacite > memoire_tampon_max()) { free(resultat); interpreteur_erreur(ligne, "texte trop long"); }
                capacite *= 2;
                resultat = memoire_reallouer(resultat, capacite);
            }
            memcpy(resultat + ecrit, debut, n);
            memcpy(resultat + ecrit + n, nouveau, nouveau_len);
            ecrit += n + nouveau_len;
            debut = trouve + ancien_len;
        }
        memcpy(resultat + ecrit, debut, (size_t)(fin - debut));
        int ascii = texte_est_ascii(source) && texte_est_ascii(nouveau);
        Valeur v = (ascii ? valeur_texte_ascii : valeur_texte_n)(resultat, ecrit + (size_t)(fin - debut));
        free(resultat);
        return v;
    }

    if (NOM_EST(nom, "majuscules") || NOM_EST(nom, "minuscules")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'majuscules' et 'minuscules' attendent 1 argument: texte");
        exiger_texte(args[0], ligne, nom);
        int vers_maj = strcmp(nom, "majuscules") == 0;
        const char *source = args[0].comme.texte;
        size_t taille = strlen(source), ecrit = 0;
        if (texte_est_ascii(source)) {
            const unsigned char premiere = vers_maj ? 'a' : 'A';
            char lettre[2] = {0};
            Valeur v = taille > 1 ? valeur_texte_ascii(source, taille) : valeur_rien();
            char *dehors = taille > 1 ? v.comme.texte : lettre;
            for (size_t i = 0; i < taille; i++) {
                unsigned char c = (unsigned char)source[i];
                dehors[i] = (char)(c ^ (((unsigned char)(c - premiere) < 26) << 5));
            }
            return taille > 1 ? v : valeur_texte_ascii(lettre, taille);
        }
        memoire_exiger_tampon(taille, ligne);
        char *resultat = memoire_allouer(taille * 2 + 4);
        for (size_t i = 0; i < taille;) {
            int32_t code;
            unsigned char c = (unsigned char)source[i];
            if (c < 0x80) {
                int lettre = (unsigned char)(c - (vers_maj ? 'a' : 'A')) < 26;
                resultat[ecrit++] = (char)(lettre ? c ^ 0x20 : c);
                i++;
                continue;
            }
            int n = utf8_lire(source + i, taille - i, &code);
            if (code < 0) resultat[ecrit++] = source[i];
            else ecrit += (size_t)utf8_ecrire(vers_maj ? utf8_majuscule(code) : utf8_minuscule(code), resultat + ecrit);
            i += (size_t)n;
        }
        Valeur v = valeur_texte_n(resultat, ecrit);
        free(resultat);
        return v;
    }

    if (NOM_EST(nom, "rogner")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'rogner' attend 1 argument: texte");
        exiger_texte(args[0], ligne, "rogner");
        const char *source = args[0].comme.texte;
        const char *debut = source;
        while (*debut && isspace((unsigned char)*debut)) debut++;
        const char *fin = source + strlen(source);
        while (fin > debut && isspace((unsigned char)*(fin - 1))) fin--;
        char *resultat = memoire_allouer((size_t)(fin - debut) + 1);
        memcpy(resultat, debut, (size_t)(fin - debut));
        resultat[fin - debut] = '\0';
        Valeur v = valeur_texte(resultat);
        free(resultat);
        return v;
    }

    if (NOM_EST(nom, "commence_par")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'commence_par' attend 2 arguments: texte et prefixe");
        exiger_texte(args[0], ligne, "commence_par");
        exiger_texte(args[1], ligne, "commence_par");
        size_t len_prefixe = strlen(args[1].comme.texte);
        if (len_prefixe > strlen(args[0].comme.texte)) return valeur_booleen(0);
        return valeur_booleen(strncmp(args[0].comme.texte, args[1].comme.texte, len_prefixe) == 0);
    }

    if (NOM_EST(nom, "finit_par")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'finit_par' attend 2 arguments: texte et suffixe");
        exiger_texte(args[0], ligne, "finit_par");
        exiger_texte(args[1], ligne, "finit_par");
        size_t len_source = strlen(args[0].comme.texte);
        size_t len_suffixe = strlen(args[1].comme.texte);
        if (len_suffixe > len_source) return valeur_booleen(0);
        return valeur_booleen(strcmp(args[0].comme.texte + (len_source - len_suffixe), args[1].comme.texte) == 0);
    }

    if (NOM_EST(nom, "sous_texte")) {
        if (nb_args != 3) interpreteur_erreur(ligne, "'sous_texte' attend 3 arguments: texte, debut et fin");
        exiger_texte(args[0], ligne, "sous_texte");
        if (!valeur_est_nombre(args[1]) || !valeur_est_nombre(args[2])) {
            interpreteur_erreur(ligne, "'sous_texte' attend des indices numeriques");
        }
        Texte *t = texte_entete(args[0].comme.texte);
        size_t debut = borner(args[1], t->caracteres), fin = borner(args[2], t->caracteres);
        if (debut >= fin) return valeur_texte("");
        size_t octet_debut = texte_decalage(t, debut);
        size_t octets = texte_decalage(t, fin) - octet_debut;
        return valeur_texte_n(t->donnees + octet_debut, octets);
    }

    if (NOM_EST(nom, "inverse")) {
        if (nb_args != 1) interpreteur_erreur(ligne, "'inverse' attend 1 argument: texte");
        exiger_texte(args[0], ligne, "inverse");
        const char *source = args[0].comme.texte;
        size_t taille = strlen(source);
        memoire_exiger_tampon(taille, ligne);
        char *resultat = memoire_allouer(taille);
        for (size_t i = 0; i < taille;) {
            int32_t code;
            size_t n = (size_t)utf8_lire(source + i, taille - i, &code);
            memcpy(resultat + taille - i - n, source + i, n);
            i += n;
        }
        Valeur v = valeur_texte_n(resultat, taille);
        free(resultat);
        return v;
    }

    if (NOM_EST(nom, "position")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'position' attend 2 arguments: texte et recherche");
        exiger_texte(args[0], ligne, "position");
        exiger_texte(args[1], ligne, "position");
        const char *trouve = strstr(args[0].comme.texte, args[1].comme.texte);
        if (!trouve) return valeur_entier(-1);
        return valeur_entier((int64_t)utf8_compter(args[0].comme.texte, (size_t)(trouve - args[0].comme.texte)));
    }

    if (NOM_EST(nom, "contient_texte")) {
        if (nb_args != 2) interpreteur_erreur(ligne, "'contient_texte' attend 2 arguments: texte et recherche");
        exiger_texte(args[0], ligne, "contient_texte");
        exiger_texte(args[1], ligne, "contient_texte");
        return valeur_booleen(strstr(args[0].comme.texte, args[1].comme.texte) != NULL);
    }

    return valeur_rien();
}
