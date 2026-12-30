#include "natifs_json.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "erreur.h"
#include "interpreteur.h"
#include "memoire.h"
#include "utf8.h"

#define PROFONDEUR_JSON 200

int natifs_json_est(const char *nom) {
    return strcmp(nom, "json_lire") == 0 || strcmp(nom, "json_ecrire") == 0;
}

typedef struct { char *s; size_t n, capacite; } Tampon;

/* Une erreur pendant l'ecriture ne passe pas par free : on verifie avant. */
static void tampon_ajouter(Tampon *t, const char *s, size_t n) {
    if (n == 0) return;
    if (t->n + n > t->capacite) {
        t->capacite = (t->n + n) * 2;
        t->s = memoire_reallouer(t->s, t->capacite);
    }
    memcpy(t->s + t->n, s, n);
    t->n += n;
}

/* ------------------------------------------------------------------ */
/* lecture                                                            */

typedef struct { const char *debut, *p, *fin; int ligne; Tampon t; } Lecteur;

static _Noreturn void refuser(Lecteur *l, const char *raison) {
    size_t position = utf8_compter(l->debut, (size_t)(l->p - l->debut)) + 1;
    free(l->t.s);
    erreur_levee_f(l->ligne, "JSON invalide au caractere %llu : %s", (unsigned long long)position, raison);
}

static void passer_blancs(Lecteur *l) {
    while (l->p < l->fin && (*l->p == ' ' || *l->p == '\t' || *l->p == '\n' || *l->p == '\r')) l->p++;
}

static int lire_hexa(Lecteur *l) {
    int code = 0;
    for (int i = 0; i < 4; i++, l->p++) {
        char c = l->p < l->fin ? *l->p : '\0';
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) refuser(l, "\\u attend 4 chiffres hexadecimaux");
        code = code * 16 + v;
    }
    return code;
}

static Valeur lire_texte(Lecteur *l) {
    l->p++;
    l->t.n = 0;
    for (;;) {
        if (l->p >= l->fin) refuser(l, "guillemet de fin manquant");
        unsigned char c = (unsigned char)*l->p;
        if (c == '"') { l->p++; break; }
        if (c < 0x20) refuser(l, "retour a la ligne ou tabulation dans un texte");
        if (c != '\\') {
            const char *d = l->p;
            while (l->p < l->fin && *l->p != '"' && *l->p != '\\' && (unsigned char)*l->p >= 0x20) l->p++;
            tampon_ajouter(&l->t, d, (size_t)(l->p - d));
            continue;
        }
        l->p++;
        char e = l->p < l->fin ? *l->p++ : '\0';
        static const char codes[] = "\"\\/bfnrt", valeurs[] = "\"\\/\b\f\n\r\t";
        const char *k = e ? strchr(codes, e) : NULL;
        if (k) { tampon_ajouter(&l->t, &valeurs[k - codes], 1); continue; }
        if (e != 'u') refuser(l, "caractere inattendu apres \\");
        int32_t code = lire_hexa(l);
        if (code >= 0xD800 && code < 0xDC00 && l->fin - l->p >= 6 && l->p[0] == '\\' && l->p[1] == 'u') {
            l->p += 2;
            int bas = lire_hexa(l);
            if (bas < 0xDC00 || bas > 0xDFFF) refuser(l, "caractere Unicode incomplet");
            code = 0x10000 + ((code - 0xD800) << 10) + (bas - 0xDC00);
        }
        if (code == 0 || (code >= 0xD800 && code < 0xE000)) refuser(l, "caractere Unicode non accepte");
        char d[4];
        tampon_ajouter(&l->t, d, (size_t)utf8_ecrire(code, d));
    }
    return valeur_texte_n(l->t.s ? l->t.s : "", l->t.n);
}

static Valeur lire_nombre(Lecteur *l) {
    const char *d = l->p;
    int reel = 0;
    if (*l->p == '-') l->p++;
#define CHIFFRE (l->p < l->fin && *l->p >= '0' && *l->p <= '9')
    if (!CHIFFRE) refuser(l, "valeur inattendue");
    if (*l->p == '0') l->p++;
    else while (CHIFFRE) l->p++;
    if (CHIFFRE) refuser(l, "un nombre ne commence pas par 0");
    if (l->p < l->fin && *l->p == '.') {
        l->p++; reel = 1;
        if (!CHIFFRE) refuser(l, "chiffre attendu apres le point");
        while (CHIFFRE) l->p++;
    }
    if (l->p < l->fin && (*l->p == 'e' || *l->p == 'E')) {
        l->p++; reel = 1;
        if (l->p < l->fin && (*l->p == '+' || *l->p == '-')) l->p++;
        if (!CHIFFRE) refuser(l, "chiffre attendu apres l'exposant");
        while (CHIFFRE) l->p++;
    }
#undef CHIFFRE
    /* la source finit par un zero : strtoll et strtod s'arretent au meme endroit */
    if (!reel) {
        errno = 0;
        long long v = strtoll(d, NULL, 10);
        if (errno != ERANGE) return valeur_entier(v);
    }
    double v = strtod(d, NULL);
    if (!isfinite(v)) refuser(l, "nombre trop grand");
    return valeur_reel(v);
}

static int mot(Lecteur *l, const char *m) {
    size_t n = strlen(m);
    if ((size_t)(l->fin - l->p) < n || memcmp(l->p, m, n) != 0) return 0;
    l->p += n;
    return 1;
}

static Valeur lire_valeur(Lecteur *l, int profondeur) {
    if (profondeur > PROFONDEUR_JSON) refuser(l, "trop de niveaux imbriques");
    passer_blancs(l);
    if (l->p >= l->fin) refuser(l, "texte incomplet");
    char c = *l->p;
    if (c == '"') return lire_texte(l);
    if (c != '[' && c != '{') {
        if (mot(l, "true")) return valeur_booleen(1);
        if (mot(l, "false")) return valeur_booleen(0);
        if (mot(l, "null")) return valeur_rien();
        return lire_nombre(l);
    }
    /* le ramasse-miettes ne passe qu'entre deux instructions du script */
    Valeur v = c == '[' ? valeur_liste_vide() : valeur_dico_vide();
    char ferme = c == '[' ? ']' : '}';
    l->p++;
    passer_blancs(l);
    if (l->p < l->fin && *l->p == ferme) { l->p++; return v; }
    for (;;) {
        if (c == '[') {
            liste_ajoute(v.comme.liste, lire_valeur(l, profondeur + 1));
        } else {
            passer_blancs(l);
            if (l->p >= l->fin || *l->p != '"') refuser(l, "cle entre guillemets attendue");
            Valeur cle = lire_texte(l);
            passer_blancs(l);
            if (l->p >= l->fin || *l->p != ':') refuser(l, "':' attendu apres la cle");
            l->p++;
            dico_definir(v.comme.dico, cle, lire_valeur(l, profondeur + 1));
        }
        passer_blancs(l);
        if (l->p < l->fin && *l->p == ',') { l->p++; continue; }
        if (l->p < l->fin && *l->p == ferme) { l->p++; return v; }
        refuser(l, c == '[' ? "',' ou ']' attendu" : "',' ou '}' attendu");
    }
}

/* ------------------------------------------------------------------ */
/* ecriture                                                           */

static void ecrire_texte(Tampon *t, const char *s, size_t n) {
    tampon_ajouter(t, "\"", 1);
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        int32_t code;
        int k = utf8_lire(s + i, n - i, &code);
        char e[8];
        if (code < 0) tampon_ajouter(t, "\xEF\xBF\xBD", 3); /* octet illisible */
        else if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = (char)c; tampon_ajouter(t, e, 2); }
        else if (c == '\n') tampon_ajouter(t, "\\n", 2);
        else if (c < 0x20) tampon_ajouter(t, e, (size_t)snprintf(e, sizeof(e), "\\u%04x", c));
        else tampon_ajouter(t, s + i, (size_t)k);
        i += (size_t)k;
    }
    tampon_ajouter(t, "\"", 1);
}

static const char *ecrire_valeur(Tampon *t, Valeur v, int profondeur) {
    char nombre[64];
    if (profondeur > PROFONDEUR_JSON) return "structure trop imbriquee ou qui se contient elle-meme";
    if (t->n > memoire_tampon_max()) return "texte trop long";
    switch (v.type) {
        case V_RIEN: tampon_ajouter(t, "null", 4); return NULL;
        case V_BOOLEEN: tampon_ajouter(t, v.comme.booleen ? "true" : "false", v.comme.booleen ? 4 : 5); return NULL;
        case V_ENTIER: tampon_ajouter(t, nombre, (size_t)snprintf(nombre, sizeof(nombre), "%lld", (long long)v.comme.entier)); return NULL;
        case V_REEL: {
            if (!isfinite(v.comme.reel)) return "un nombre infini ou indefini n'existe pas en JSON";
            int k = 0;
            for (int precision = 15; precision <= 17; precision++) {
                k = snprintf(nombre, sizeof(nombre) - 2, "%.*g", precision, v.comme.reel);
                if (strtod(nombre, NULL) == v.comme.reel) break;
            }
            /* 2.0 doit redevenir un reel a la lecture */
            if (!strpbrk(nombre, ".e")) { memcpy(nombre + k, ".0", 3); k += 2; }
            tampon_ajouter(t, nombre, (size_t)k);
            return NULL;
        }
        case V_TEXTE: ecrire_texte(t, v.comme.texte, texte_entete(v.comme.texte)->octets); return NULL;
        case V_LISTE:
            tampon_ajouter(t, "[", 1);
            for (int i = 0; i < v.comme.liste->compte; i++) {
                if (i) tampon_ajouter(t, ", ", 2);
                const char *e = ecrire_valeur(t, v.comme.liste->elements[i], profondeur + 1);
                if (e) return e;
            }
            tampon_ajouter(t, "]", 1);
            return NULL;
        case V_DICO: {
            int premier = 1;
            tampon_ajouter(t, "{", 1);
            for (int i = 0; i < v.comme.dico->utilisees; i++) {
                EntreeDico *d = &v.comme.dico->entrees[i];
                if (!d->presente) continue;
                if (!premier) tampon_ajouter(t, ", ", 2);
                premier = 0;
                char *cle = valeur_formater(d->cle);
                ecrire_texte(t, cle, strlen(cle));
                free(cle);
                tampon_ajouter(t, ": ", 2);
                const char *e = ecrire_valeur(t, d->valeur, profondeur + 1);
                if (e) return e;
            }
            tampon_ajouter(t, "}", 1);
            return NULL;
        }
        default: return "une fonction ou un module ne s'ecrit pas en JSON";
    }
}

Valeur natifs_json_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (nb_args != 1) erreur_levee_f(ligne, "'%s' attend 1 argument", nom);
    if (NOM_EST(nom, "json_lire")) {
        if (args[0].type != V_TEXTE) erreur_lever(ligne, "json.lire attend du texte");
        const char *s = args[0].comme.texte;
        Lecteur l = {s, s, s + texte_entete(s)->octets, ligne, {NULL, 0, 0}};
        Valeur v = lire_valeur(&l, 0);
        passer_blancs(&l);
        if (l.p != l.fin) refuser(&l, "texte en trop a la fin");
        free(l.t.s);
        return v;
    }
    Tampon t = {NULL, 0, 0};
    const char *erreur = ecrire_valeur(&t, args[0], 0);
    if (erreur) { free(t.s); erreur_lever(ligne, erreur); }
    Valeur v = valeur_texte_n(t.s, t.n);
    free(t.s);
    return v;
}
