#include "lexer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "erreur.h"
#include "memoire.h"
#include "symbole.h"
#include "utf8.h"

typedef struct { const char *mot; TypeJeton type; } MotCle;

static const MotCle MOTS_CLES[] = {
    {"soit", T_SOIT}, {"affiche", T_AFFICHE}, {"demande", T_DEMANDE},
    {"si", T_SI}, {"alors", T_ALORS}, {"sinon", T_SINON},
    {"tantque", T_TANTQUE}, {"pour", T_POUR}, {"de", T_DE},
    {"jusqua", T_JUSQUA}, {"pas", T_PAS}, {"chaque", T_CHAQUE}, {"dans", T_DANS},
    {"fonction", T_FONCTION}, {"retourne", T_RETOURNE},
    {"vrai", T_VRAI}, {"faux", T_FAUX}, {"rien", T_RIEN},
    {"et", T_ET}, {"ou", T_OU}, {"non", T_NON},
    {"arrete", T_ARRETE}, {"continue", T_CONTINUE},
    {"importe", T_IMPORTE}, {"comme", T_COMME},
};
#define NB_MOTS_CLES (sizeof(MOTS_CLES) / sizeof(MOTS_CLES[0]))

_Noreturn static void erreur_lexicale(int ligne, const char *msg) { erreur_ecriture(ligne, msg); }

static void ajouter(ListeJetons *l, Jeton j) {
    if (l->compte >= l->capacite) {
        l->capacite = l->capacite ? l->capacite * 2 : 64;
        l->jetons = memoire_reallouer(l->jetons, sizeof(Jeton) * (size_t)l->capacite);
    }
    l->jetons[l->compte++] = j;
}

static Jeton jeton_simple(TypeJeton type, int ligne) {
    Jeton j = {0};
    j.type = type;
    j.ligne = ligne;
    return j;
}

typedef struct { const char *sym; TypeJeton type; } Ponctuation;
static const Ponctuation SYMBOLES[] = {
    {"==", T_EGAL_EGAL}, {"!=", T_DIFFERENT}, {"<=", T_INF_EGAL}, {">=", T_SUP_EGAL},
    {"+=", T_PLUS_EGAL}, {"-=", T_MOINS_EGAL}, {"*=", T_FOIS_EGAL}, {"/=", T_DIVISE_EGAL}, {"%=", T_MODULO_EGAL},
    {"+", T_PLUS}, {"-", T_MOINS}, {"*", T_FOIS}, {"/", T_DIVISE}, {"%", T_MODULO},
    {"=", T_EGAL}, {"<", T_INF}, {">", T_SUP},
    {"(", T_PARO}, {")", T_PARF}, {"[", T_CROCHET_O}, {"]", T_CROCHET_F},
    {"{", T_ACCOLADE_O}, {"}", T_ACCOLADE_F},
    {":", T_DEUX_POINTS}, {",", T_VIRGULE}, {".", T_POINT},
};
#define NB_SYMBOLES (sizeof(SYMBOLES) / sizeof(SYMBOLES[0]))

typedef struct {
    ListeJetons jetons;
    const char *s;
    size_t i, n;
    int ligne;
    int espace_vu;
    /* parentheses, crochets et accolades ouverts : tant qu'il en reste, un
       retour a la ligne n'est qu'une espace */
    struct { char attendu; char ouvrant; int ligne; } *ouverts;
    int nb_ouverts, capacite_ouverts;
} Lexer;

static void emettre(Lexer *x, Jeton j) {
    j.espace_avant = x->espace_vu;
    x->espace_vu = 0;
    ajouter(&x->jetons, j);
}

char *lexer_decoder_texte(const char *brut, size_t n, size_t *octets) {
    char *d = memoire_allouer(n + 1);
    size_t t = 0;
    for (size_t i = 0; i < n; i++) {
        char c = brut[i];
        if (c == '\\' && i + 1 < n) {
            c = brut[++i];
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'r') c = '\r';
        }
        d[t++] = c;
    }
    d[t] = '\0';
    *octets = t;
    return d;
}

/* Indice du guillemet fermant, j etant l'indice de l'ouvrant : " ou '. */
static size_t fin_texte(Lexer *x, size_t j) {
    char guillemet = x->s[j++];
    while (j < x->n && x->s[j] != guillemet && x->s[j] != '\n') j += x->s[j] == '\\' ? 2 : 1;
    if (j >= x->n || x->s[j] != guillemet) erreur_lexicale(x->ligne, "chaine de texte non terminee");
    return j;
}

static size_t fin_texte_f(Lexer *x, size_t j) {
    char guillemet = x->s[j++];
    int profondeur = 0;
    for (;; j++) {
        if (j >= x->n || x->s[j] == '\n') {
            erreur_lexicale(x->ligne, profondeur ? "accolade non fermee dans un texte f\"...\"" : "chaine de texte non terminee");
        }
        char c = x->s[j];
        if (profondeur == 0) {
            if (c == guillemet) return j;
            if (c == '\\') j++;
            else if (c == '{' && j + 1 < x->n && x->s[j + 1] == '{') j++;
            else if (c == '{') profondeur = 1;
        } else if (c == '"' || c == '\'') {
            j = fin_texte(x, j);
        } else if (c == '{') {
            profondeur++;
        } else if (c == '}') {
            profondeur--;
        }
    }
}

static void lire_nombre(Lexer *x) {
    size_t j = x->i;
    int reel = 0;
    while (j < x->n && isdigit((unsigned char)x->s[j])) j++;
    if (j < x->n && x->s[j] == '.') {
        reel = 1;
        j++;
        while (j < x->n && isdigit((unsigned char)x->s[j])) j++;
    }
    if (j < x->n && (x->s[j] == 'e' || x->s[j] == 'E')) {
        size_t k = j + 1;
        if (k < x->n && (x->s[k] == '+' || x->s[k] == '-')) k++;
        if (k < x->n && isdigit((unsigned char)x->s[k])) {
            reel = 1;
            j = k;
            while (j < x->n && isdigit((unsigned char)x->s[j])) j++;
        }
    }
    size_t longueur = j - x->i;
    char *brut = memoire_allouer(longueur + 1);
    memcpy(brut, x->s + x->i, longueur);
    brut[longueur] = '\0';
    Jeton jt = jeton_simple(reel ? T_NOMBRE_REEL : T_NOMBRE_ENTIER, x->ligne);
    errno = 0;
    if (reel) jt.reel = strtod(brut, NULL);
    else jt.entier = strtoll(brut, NULL, 10);
    int trop_grand = !reel && errno == ERANGE;
    free(brut);
    if (trop_grand) erreur_lexicale(x->ligne, "nombre entier trop grand (ajouter .0 pour en faire un reel)");
    emettre(x, jt);
    x->i = j;
}

/* Longueur en octets du caractere de nom place en j, 0 si ce n'en est pas un. */
static int caractere_nom(Lexer *x, size_t j, int premier) {
    if (j >= x->n) return 0;
    unsigned char c = (unsigned char)x->s[j];
    if (c < 0x80) return isalpha(c) || c == '_' || (!premier && isdigit(c));
    int32_t code;
    int k = utf8_lire(x->s + j, x->n - j, &code);
    return utf8_est_lettre(code) ? k : 0;
}

static void lire_nom(Lexer *x) {
    size_t j = x->i;
    int k;
    while ((k = caractere_nom(x, j, j == x->i)) > 0) j += (size_t)k;
    size_t longueur = j - x->i;
    const char *mot = x->s + x->i;

    if (longueur == 1 && mot[0] == 'f' && j < x->n && (x->s[j] == '"' || x->s[j] == '\'')) {
        size_t fin = fin_texte_f(x, j);
        Jeton jt = jeton_simple(T_TEXTE_F, x->ligne);
        jt.texte = x->s + j + 1;
        jt.octets = fin - j - 1;
        emettre(x, jt);
        x->i = fin + 1;
        return;
    }

    Jeton jt = jeton_simple(T_IDENT, x->ligne);
    for (size_t m = 0; m < NB_MOTS_CLES; m++) {
        if (strlen(MOTS_CLES[m].mot) == longueur && memcmp(mot, MOTS_CLES[m].mot, longueur) == 0) {
            jt.type = MOTS_CLES[m].type;
            break;
        }
    }
    if (jt.type == T_IDENT) jt.texte = symbole_interner(mot, longueur);
    emettre(x, jt);
    x->i = j;
}

static void ouvrir(Lexer *x, char ouvrant, char attendu) {
    if (x->nb_ouverts >= x->capacite_ouverts) {
        x->capacite_ouverts = x->capacite_ouverts ? x->capacite_ouverts * 2 : 16;
        x->ouverts = memoire_reallouer(x->ouverts, sizeof(*x->ouverts) * (size_t)x->capacite_ouverts);
    }
    x->ouverts[x->nb_ouverts].ouvrant = ouvrant;
    x->ouverts[x->nb_ouverts].attendu = attendu;
    x->ouverts[x->nb_ouverts++].ligne = x->ligne;
}

static void lire_symbole(Lexer *x) {
    const char *p = x->s + x->i;
    size_t reste = x->n - x->i;
    for (size_t k = 0; k < NB_SYMBOLES; k++) {
        size_t sl = strlen(SYMBOLES[k].sym);
        if (sl > reste || memcmp(p, SYMBOLES[k].sym, sl) != 0) continue;
        if (*p == '(') ouvrir(x, '(', ')');
        else if (*p == '[') ouvrir(x, '[', ']');
        else if (*p == '{') ouvrir(x, '{', '}');
        else if (*p == ')' || *p == ']' || *p == '}') {
            if (x->nb_ouverts == 0) erreur_ecriture_f(x->ligne, "'%c' sans ouverture correspondante", *p);
            if (x->ouverts[x->nb_ouverts - 1].attendu != *p) {
                erreur_ecriture_f(x->ligne, "'%c' attendu mais '%c' trouve", x->ouverts[x->nb_ouverts - 1].attendu, *p);
            }
            x->nb_ouverts--;
        }
        emettre(x, jeton_simple(SYMBOLES[k].type, x->ligne));
        x->i += sl;
        return;
    }

    int32_t code;
    int k = utf8_lire(p, reste, &code);
    if (code == 0xAB || code == 0xBB || (code >= 0x2018 && code <= 0x201F)) {
        erreur_lexicale(x->ligne, "guillemet typographique : utiliser le guillemet droit \"");
    }
    if (code < 0) erreur_lexicale(x->ligne, "caractere illisible : le fichier doit etre enregistre en UTF-8");
    if (code < 32 || code == 127) erreur_ecriture_f(x->ligne, "caractere de controle inattendu (code %d)", (int)code);
    erreur_ecriture_f(x->ligne, "caractere inattendu: '%.*s'", k, p);
}

/* Lit les jetons jusqu'a la fin de la ligne logique ; x->i reste sur le '\n'. */
static void lire_ligne_logique(Lexer *x) {
    while (x->i < x->n) {
        char c = x->s[x->i];
        if (c == '\n') {
            if (x->nb_ouverts == 0) return;
            x->ligne++;
            x->i++;
            x->espace_vu = 1;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            x->i++;
            x->espace_vu = 1;
        } else if (c == '\xC2' && x->i + 1 < x->n && x->s[x->i + 1] == '\xA0') { /* espace insecable */
            x->i += 2;
            x->espace_vu = 1;
        } else if (c == '#') {
            while (x->i < x->n && x->s[x->i] != '\n') x->i++;
        } else if (c == '"' || c == '\'') {
            size_t fin = fin_texte(x, x->i);
            Jeton jt = jeton_simple(T_TEXTE, x->ligne);
            jt.texte = lexer_decoder_texte(x->s + x->i + 1, fin - x->i - 1, &jt.octets);
            emettre(x, jt);
            x->i = fin + 1;
        } else if (isdigit((unsigned char)c)) {
            lire_nombre(x);
        } else if (caractere_nom(x, x->i, 1)) {
            lire_nom(x);
        } else {
            lire_symbole(x);
        }
    }
}

static void verifier_fermetures(Lexer *x) {
    if (x->nb_ouverts > 0) {
        erreur_ecriture_f(x->ouverts[x->nb_ouverts - 1].ligne, "'%c' jamais ferme", x->ouverts[x->nb_ouverts - 1].ouvrant);
    }
    free(x->ouverts);
}

ListeJetons lexer_tokeniser_expression(const char *source, size_t n, int ligne) {
    Lexer x = { .s = source, .n = n, .ligne = ligne };
    lire_ligne_logique(&x);
    verifier_fermetures(&x);
    ajouter(&x.jetons, jeton_simple(T_FIN, ligne));
    return x.jetons;
}

ListeJetons lexer_tokeniser(const char *source) {
    Lexer x = { .s = source, .n = strlen(source), .ligne = 1 };
    if (strncmp(source, "\xEF\xBB\xBF", 3) == 0) x.i = 3;

    int *indentations = memoire_allouer(sizeof(int) * 16);
    int profondeur = 0, capacite = 16;
    indentations[0] = 0;

    while (x.i < x.n) {
        int indentation = 0;
        while (x.i < x.n && x.s[x.i] == ' ') { x.i++; indentation++; }
        size_t j = x.i;
        while (j < x.n && (x.s[j] == ' ' || x.s[j] == '\t' || x.s[j] == '\r')) j++;
        if (j < x.n && x.s[j] != '\n' && x.s[j] != '#') {
            if (x.s[x.i] == '\t') erreur_lexicale(x.ligne, "les tabulations ne sont pas autorisees pour l'indentation, utilisez des espaces");
            if (indentation > indentations[profondeur]) {
                if (++profondeur >= capacite) {
                    capacite *= 2;
                    indentations = memoire_reallouer(indentations, sizeof(int) * (size_t)capacite);
                }
                indentations[profondeur] = indentation;
                ajouter(&x.jetons, jeton_simple(T_INDENT, x.ligne));
            } else {
                while (indentation < indentations[profondeur]) {
                    profondeur--;
                    ajouter(&x.jetons, jeton_simple(T_DEDENT, x.ligne));
                }
                if (indentation != indentations[profondeur]) erreur_lexicale(x.ligne, "indentation incoherente");
            }
            x.espace_vu = 0;
            lire_ligne_logique(&x);
            ajouter(&x.jetons, jeton_simple(T_NOUVELLE_LIGNE, x.ligne));
        } else {
            while (x.i < x.n && x.s[x.i] != '\n') x.i++;
        }
        if (x.i < x.n) { x.i++; x.ligne++; }
    }
    verifier_fermetures(&x);

    while (profondeur-- > 0) ajouter(&x.jetons, jeton_simple(T_DEDENT, x.ligne));
    ajouter(&x.jetons, jeton_simple(T_FIN, x.ligne));
    free(indentations);
    return x.jetons;
}
