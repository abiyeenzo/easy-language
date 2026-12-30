#include "conseil.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "analyseur.h"
#include "erreur.h"
#include "lexer.h"
#include "memoire.h"

#define LIGNE_MAX 200
#define TAILLE 512

/* ------------------------------------------------------------------ */
/* outils                                                             */

static int lettre(char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80; }

static int commence(const char *s, const char *mot) {
    size_t n = strlen(mot);
    return !strncmp(s, mot, n) && !lettre(s[n]);
}

/* Remplace n octets de l places en p ; 0 si le resultat ne tient pas. */
static int remplacer(char *l, size_t p, size_t n, const char *par) {
    size_t total = strlen(l), k = strlen(par);
    if (total - n + k >= TAILLE) return 0;
    memmove(l + p + k, l + p + n, total - p - n + 1);
    memcpy(l + p, par, k);
    return 1;
}

/* Fin du texte entre guillemets ouvert en p, ou de la ligne. */
static size_t apres_texte(const char *l, size_t p) {
    char guillemet = l[p++];
    while (l[p] && l[p] != guillemet) p += l[p] == '\\' && l[p + 1] ? 2 : 1;
    return l[p] ? p + 1 : p;
}

/* Fin du code : avant le commentaire et les espaces. */
static size_t fin_code(const char *l) {
    size_t p = 0, fin = 0;
    while (l[p] && l[p] != '#') {
        if (l[p] == '"' || l[p] == '\'') { p = apres_texte(l, p); fin = p; }
        else if (l[p++] != ' ') fin = p;
    }
    return fin;
}

static int bloc(const char *l) {
    static const char *const mots[] = {"si", "sinon", "tantque", "pour", "fonction", "classe", "essaie", "attrape"};
    for (size_t i = 0; i < sizeof(mots) / sizeof(mots[0]); i++) if (commence(l, mots[i])) return 1;
    return 0;
}

static int avec_alors(const char *l) {
    return commence(l, "si") || commence(l, "tantque") || commence(l, "pour") || !strncmp(l, "sinon si ", 9);
}

/* Applique f a chaque mot hors des textes et des commentaires. */
static int chaque_mot(char *l, const char *(*f)(const char *, size_t)) {
    int change = 0;
    for (size_t p = 0; l[p] && l[p] != '#';) {
        if (l[p] == '"' || l[p] == '\'') { p = apres_texte(l, p); continue; }
        if (!lettre(l[p])) { p++; continue; }
        size_t n = 0;
        while (lettre(l[p + n])) n++;
        const char *par = p > 0 && l[p - 1] == '.' ? NULL : f(l + p, n);
        if (par && remplacer(l, p, n, par)) { change = 1; n = strlen(par); }
        p += n;
    }
    return change;
}

static int chaque_suite(char *l, const char *suite, const char *par) {
    int change = 0;
    size_t n = strlen(suite);
    for (size_t p = 0; l[p] && l[p] != '#';) {
        if (!strncmp(l + p, suite, n)) {
            if (!remplacer(l, p, n, par)) return change;
            change = 1;
            p += strlen(par);
        } else if (l[p] == '"' || l[p] == '\'') p = apres_texte(l, p);
        else p++;
    }
    return change;
}

/* ------------------------------------------------------------------ */
/* corrections                                                        */

const char *conseil_mot(const char *mot, size_t n) {
    static const char *const paires[][2] = {
        {"print", "affiche"}, {"println", "affiche"}, {"echo", "affiche"}, {"afficher", "affiche"}, {"input", "demande"}, {"if", "si"}, {"else", "sinon"},
        {"elif", "sinon si"}, {"then", "alors"}, {"while", "tantque"}, {"for", "pour"}, {"def", "fonction"}, {"function", "fonction"},
        {"return", "retourne"}, {"retourner", "retourne"}, {"class", "classe"}, {"import", "importe"}, {"importer", "importe"}, {"let", "soit"}, {"var", "soit"}, {"const", "soit"},
        {"break", "arrete"}, {"arrêter", "arrete"}, {"arrête", "arrete"}, {"try", "essaie"}, {"except", "attrape"}, {"catch", "attrape"},
        {"True", "vrai"}, {"true", "vrai"}, {"False", "faux"}, {"false", "faux"}, {"None", "rien"}, {"null", "rien"},
        {"and", "et"}, {"or", "ou"}, {"not", "non"}, {"in", "dans"}, {"len", "longueur"}, {"self", "soi"},
        {"sinonsi", "sinon si"}, {"jusquà", "jusqua"}, {"jusque", "jusqua"},
    };
    for (size_t i = 0; i < sizeof(paires) / sizeof(paires[0]); i++) {
        if (strlen(paires[i][0]) == n && !strncmp(paires[i][0], mot, n)) return paires[i][1];
    }
    return NULL;
}

static int guillemets(char *l) {
    static const char *const typo[] = {"« ", " »", "«", "»", "“", "”", "„"};
    if (strchr(l, '"')) return 0;
    int change = 0;
    for (size_t i = 0; i < sizeof(typo) / sizeof(typo[0]); i++) {
        for (char *p; (p = strstr(l, typo[i])) != NULL; change = 1) {
            if (!remplacer(l, (size_t)(p - l), strlen(typo[i]), "\"")) return change;
        }
    }
    return change;
}

static int ponctuation(char *l) {
    int change = 0;
    static const char *const paires[][2] = {
        {"&&", "et"}, {"||", "ou"}, {"=<", "<="}, {"=>", ">="}, {"<>", "!="}, {"===", "=="}, {"jusqu'à", "jusqua"}, {"jusqu'a", "jusqua"},
        {"tant que ", "tantque "}, {"++", " += 1"}, {"--", " -= 1"},
    };
    for (size_t i = 0; i < sizeof(paires) / sizeof(paires[0]); i++) change |= chaque_suite(l, paires[i][0], paires[i][1]);
    size_t fin = fin_code(l);
    if (fin && l[fin - 1] == ';') change |= remplacer(l, fin - 1, 1, "");
    else if (fin && l[fin - 1] == '{' && bloc(l)) change |= remplacer(l, fin - 1, 1, ":");
    return change;
}

static int mots_etrangers(char *l) { return chaque_mot(l, conseil_mot); }

/* Une lettre en trop, en moins, changee, ou deux lettres inversees. */
static int voisin(const char *a, size_t n, const char *b) {
    size_t m = strlen(b), i = 0;
    while (i < n && i < m && a[i] == b[i]) i++;
    const char *x = a + i, *y = b + i;
    size_t rx = n - i, ry = m - i;
    if (rx == ry) {
        if (rx && !memcmp(x + 1, y + 1, rx - 1)) return 1;
        return rx > 1 && x[0] == y[1] && x[1] == y[0] && !memcmp(x + 2, y + 2, rx - 2);
    }
    if (rx == ry + 1) return !memcmp(x + 1, y, ry);
    return ry == rx + 1 && !memcmp(x, y + 1, rx);
}

static const char *mot_voisin(const char *mot, size_t n) {
    static const char *const mots[] = {"alors", "sinon", "tantque", "pour", "jusqua", "chaque", "dans", "fonction", "retourne", "affiche", "demande",
                                       "soit", "importe", "comme", "classe", "essaie", "attrape", "arrete", "continue"};
    if (n < 3) return NULL;
    for (size_t i = 0; i < sizeof(mots) / sizeof(mots[0]); i++) if (strlen(mots[i]) == n && !strncmp(mots[i], mot, n)) return NULL;
    for (size_t i = 0; i < sizeof(mots) / sizeof(mots[0]); i++) if (voisin(mot, n, mots[i])) return mots[i];
    return NULL;
}
static int fautes_de_frappe(char *l) { return chaque_mot(l, mot_voisin); }

static int pour_jusqua(char *l) {
    if (!commence(l, "pour")) return 0;
    static const char *const mots[] = {" a ", " à ", " to ", " jusque ", " .. "};
    for (size_t i = 0; i < sizeof(mots) / sizeof(mots[0]); i++) if (chaque_suite(l, mots[i], " jusqua ")) return 1;
    return 0;
}

static int pour_chaque(char *l) {
    if (!commence(l, "pour")) return 0;
    if (!strncmp(l, "pour chaque ", 12)) return chaque_suite(l, " de ", " dans ");
    return remplacer(l, 4, 0, " chaque");
}

static int comparer(char *l) {
    if (!commence(l, "si") && !commence(l, "tantque") && strncmp(l, "sinon si ", 9)) return 0;
    for (size_t p = 0; l[p] && l[p] != '#'; p++) {
        if (l[p] == '"' || l[p] == '\'') { p = apres_texte(l, p) - 1; continue; }
        if (l[p] == '=' && l[p + 1] != '=' && p && !strchr("=<>!", l[p - 1])) return remplacer(l, p, 1, "==");
    }
    return 0;
}

static int egal_oublie(char *l) {
    if (strncmp(l, "soit ", 5)) return 0;
    size_t p = 5;
    while (l[p] == ' ') p++;
    while (lettre(l[p])) p++;
    return l[p] == ' ' && remplacer(l, p, 0, " =");
}

static int parentheses_fonction(char *l) {
    if (!commence(l, "fonction")) return 0;
    size_t p = 8;
    while (l[p] == ' ') p++;
    while (lettre(l[p])) p++;
    size_t fin = fin_code(l);
    if (fin <= p) return remplacer(l, p, 0, "()");
    if (l[p] == '(') return 0;
    size_t bout = l[fin - 1] == ':' ? fin - 1 : fin;
    while (bout > p && l[bout - 1] == ' ') bout--;
    if (bout == p) return remplacer(l, p, 0, "()");
    return remplacer(l, bout, 0, ")") && remplacer(l, p, 1, "(");
}

static int alors_en_trop(char *l) {
    if (avec_alors(l) || !bloc(l)) return 0;
    return chaque_suite(l, " alors", "");
}

static int guillemet_oublie(char *l) {
    for (size_t p = 0; l[p] && l[p] != '#'; p++) {
        if (l[p] != '"' && l[p] != '\'') continue;
        char g[2] = {l[p], '\0'};
        size_t fin = apres_texte(l, p);
        if (l[fin] || (fin > p + 1 && l[fin - 1] == g[0])) { p = fin - 1; continue; }
        while (fin > p + 1 && strchr(" )]:", l[fin - 1])) fin--;
        return remplacer(l, fin, 0, g);
    }
    return 0;
}

static int fermer(char *l) {
    char attendus[32];
    size_t nb = 0, fin = fin_code(l);
    for (size_t p = 0; p < fin; p++) {
        if (l[p] == '"' || l[p] == '\'') { p = apres_texte(l, p) - 1; continue; }
        if (strchr("([{", l[p])) {
            if (nb == sizeof(attendus) - 1) return 0;
            attendus[nb++] = l[p] == '(' ? ')' : l[p] == '[' ? ']' : '}';
        } else if (strchr(")]}", l[p])) {
            if (nb && attendus[nb - 1] == l[p]) nb--;
            else if (!nb) return remplacer(l, p, 1, "");
            else return remplacer(l, p, 1, (char[]){attendus[nb - 1], '\0'});
        }
    }
    if (!nb) return 0;
    char suite[32];
    for (size_t i = 0; i < nb; i++) suite[i] = attendus[nb - 1 - i];
    suite[nb] = '\0';
    if (bloc(l) && fin && l[fin - 1] == ':') fin--;
    if (fin > 6 && !strncmp(l + fin - 6, " alors", 6)) fin -= 6;
    return remplacer(l, fin, 0, suite);
}

static int ajouter_alors(char *l) {
    size_t fin = fin_code(l);
    if (!avec_alors(l)) return 0;
    if (fin && l[fin - 1] == ':') fin--;
    while (fin && l[fin - 1] == ' ') fin--;
    if (fin > 6 && !strncmp(l + fin - 6, " alors", 6)) return 0;
    return remplacer(l, fin, 0, " alors");
}

static int ajouter_deux_points(char *l) {
    size_t fin = fin_code(l);
    return bloc(l) && fin && l[fin - 1] != ':' && remplacer(l, fin, 0, ":");
}

/* ------------------------------------------------------------------ */

static int acceptee(const char *l) {
    char programme[TAILLE * 2];
    const char *avant = commence(l, "sinon") ? "        si vrai alors:\n            affiche 0\n"
                      : commence(l, "attrape") ? "        essaie:\n            affiche 0\n" : "";
    size_t fin = fin_code(l);
    const char *apres = !bloc(l) || !fin || l[fin - 1] != ':' ? ""
                      : commence(l, "classe") ? "            fonction f(soi):\n                affiche 0\n"
                      : commence(l, "essaie") ? "            affiche 0\n        attrape e:\n            affiche 0\n" : "            affiche 0\n";
    snprintf(programme, sizeof(programme), "fonction f():\n    tantque vrai alors:\n%s        %s\n%s", avant, l, apres);
    Essai essai = {.precedent = g_essai, .message = NULL};
    int ok = 0;
    g_essai = &essai;
    if (setjmp(essai.saut) == 0) {
        analyseur_analyser(lexer_tokeniser(programme));
        ok = 1;
    }
    g_essai = essai.precedent;
    free(essai.message);
    return ok;
}

static int (*const REGLES[])(char *) = {
    guillemets, ponctuation, mots_etrangers, fautes_de_frappe, pour_jusqua, pour_chaque, comparer, egal_oublie, parentheses_fonction,
    alors_en_trop, guillemet_oublie, fermer, ajouter_alors, ajouter_deux_points,
};
#define NB_REGLES (int)(sizeof(REGLES) / sizeof(REGLES[0]))

/* Essaie toutes les suites de `reste` corrections, dans l'ordre des regles. */
static int essayer(char *l, int premiere, int reste) {
    if (reste == 0) return acceptee(l);
    for (int i = premiere; i < NB_REGLES; i++) {
        char copie[TAILLE];
        memcpy(copie, l, TAILLE);
        if (REGLES[i](copie) && essayer(copie, i + 1, reste - 1)) {
            memcpy(l, copie, TAILLE);
            return 1;
        }
    }
    return 0;
}

char *conseil_ligne(const char *ligne, size_t n) {
    static int en_cours;
    while (n && (*ligne == ' ' || *ligne == '\t')) { ligne++; n--; }
    if (en_cours || n == 0 || n > LIGNE_MAX || memchr(ligne, '\0', n)) return NULL;
    char l[TAILLE] = {0};
    memcpy(l, ligne, n);
    en_cours = 1;
    /* Correcte a elle seule : le probleme est ailleurs. */
    int trouvee = 0;
    if (!acceptee(l)) for (int k = 1; k <= 4 && !trouvee; k++) trouvee = essayer(l, 0, k);
    en_cours = 0;
    return trouvee ? memoire_dupliquer(l) : NULL;
}

static size_t mot_a(const char *s, size_t reste) {
    size_t k = 0;
    while (k < reste && s[k] != ' ') k++;
    return k;
}

static int simple(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) if (strchr("()[]{}\"'", s[i])) return 0;
    return 1;
}

char *conseil_raison(const char *message, const char *ligne, size_t n, const char *conseil) {
    int vague = !strcmp(message, "fin de ligne attendue");
    if (!conseil || (!vague && (message[0] != '\'' || !strstr(message, "' attendu")))) return NULL;
    while (n && (*ligne == ' ' || *ligne == '\t')) { ligne++; n--; }
    const char *a = ligne, *b = conseil;
    size_t ra = n, rb = strlen(conseil), ma, mb;
    /* premier mot qui differe */
    while (ma = mot_a(a, ra), mb = mot_a(b, rb), ma == mb && !memcmp(a, b, ma)) {
        if (ma == ra || mb == rb) break;
        a += ma + 1; ra -= ma + 1;
        b += mb + 1; rb -= mb + 1;
    }
    if (!simple(a, ma) || !simple(b, mb) || ma > 60 || mb > 60) return NULL;
    if (!vague && ma == mb && !memcmp(a, b, ma)) return NULL;
    char m[200];
    size_t sa = ma < ra ? mot_a(a + ma + 1, ra - ma - 1) : 0, sb = mb < rb ? mot_a(b + mb + 1, rb - mb - 1) : 0;
    if (vague && mb == ma + 1 && b[ma] == ':' && !memcmp(a, b, ma)) snprintf(m, sizeof(m), "il manque ':' en fin de ligne");
    else if (vague && ma && ma == mb && !memcmp(a, b, ma) && ra == ma && rb > mb) snprintf(m, sizeof(m), "il manque '%.*s'", (int)sb, b + mb + 1);
    else if (mb && ma && sb == ma && !memcmp(b + mb + 1, a, ma)) snprintf(m, sizeof(m), "il manque '%.*s' avant '%.*s'", (int)mb, b, (int)ma, a);
    else if (ma && mb && sa == mb && !memcmp(a + ma + 1, b, mb)) snprintf(m, sizeof(m), "'%.*s' est en trop", (int)ma, a);
    else if (ma && mb && (vague || strncmp(a, b, ma) != 0 || b[ma] != ':')) snprintf(m, sizeof(m), "ecrivez '%.*s' au lieu de '%.*s'", (int)mb, b, (int)ma, a);
    else return NULL;
    return memoire_dupliquer(m);
}

#define FAUTES_MAX 50

static const char *debut_ligne(const char *s, int ligne) {
    for (int i = 1; i < ligne && s; i++) {
        s = strchr(s, '\n');
        if (s) s++;
    }
    return s;
}

int conseil_verifier(const char *source, void (*dire)(int, const char *, const char *)) {
    char *copie = memoire_dupliquer(source);
    int nb = 0, derniere = 0;
    while (nb < FAUTES_MAX) {
        Essai essai = {.precedent = g_essai, .message = NULL};
        g_essai = &essai;
        if (setjmp(essai.saut) == 0) {
            analyseur_analyser(lexer_tokeniser(copie));
            g_essai = essai.precedent;
            break;
        }
        g_essai = essai.precedent;
        const char *l = debut_ligne(copie, essai.ligne);
        size_t n = l ? strcspn(l, "\r\n") : 0;
        char *conseil = l ? conseil_ligne(l, n) : NULL;
        char *raison = conseil_raison(essai.message, l, n, conseil);
        dire(essai.ligne, raison ? raison : essai.message, conseil);
        free(raison);
        free(essai.message);
        nb++;
        /* une correction qui ne fait pas avancer l'analyse n'aide plus */
        if (!conseil || essai.ligne == derniere) { free(conseil); break; }
        derniere = essai.ligne;
        size_t avant = (size_t)(l - copie) + strspn(l, " \t"), apres = (size_t)(l - copie) + n, k = strlen(conseil);
        char *suite = memoire_allouer(avant + k + strlen(copie + apres) + 1);
        memcpy(suite, copie, avant);
        memcpy(suite + avant, conseil, k);
        strcpy(suite + avant + k, copie + apres);
        free(conseil);
        free(copie);
        copie = suite;
    }
    free(copie);
    return nb;
}
