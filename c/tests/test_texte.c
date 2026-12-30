/* Coeur de l'editeur : frappe, annulation, coloration, propositions. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../texte.h"

static int g_ok, g_total;
static Texte t;

static void ecrire(const char *s) {
    static u16 u[4096];
    int n = 0;
    for (; s[n]; n++) u[n] = (unsigned char)s[n];
    texte_charger(&t, u, n);
}
/* | marque le curseur, ^ l'autre bout de la selection */
static void poser(const char *s) {
    char propre[4096];
    Pos c = {0, 0}, a = {-1, 0}, p = {0, 0};
    int k = 0;
    for (; *s; s++) {
        if (*s == '|') { c = p; continue; }
        if (*s == '^') { a = p; continue; }
        propre[k++] = *s;
        if (*s == '\n') { p.l++; p.c = 0; } else p.c++;
    }
    propre[k] = 0;
    ecrire(propre);
    texte_placer(&t, a.l < 0 ? c : a, 0);
    if (a.l >= 0) texte_placer(&t, c, 1);
}
static const char *lire(void) {
    static char r[8192];
    int k = 0;
    for (int l = 0; l < t.nb; l++) {
        for (int c = 0; c <= t.lignes[l].n; c++) {
            if (t.ancre.l == l && t.ancre.c == c && texte_a_selection(&t)) r[k++] = '^';
            if (t.curseur.l == l && t.curseur.c == c) r[k++] = '|';
            if (c < t.lignes[l].n) r[k++] = (char)t.lignes[l].t[c];
        }
        if (l + 1 < t.nb) r[k++] = '\n';
    }
    r[k] = 0;
    return r;
}
static void verifier(const char *nom, const char *attendu) {
    g_total++;
    if (!strcmp(lire(), attendu)) { g_ok++; return; }
    printf("ECHEC %s\n--- attendu\n%s\n--- obtenu\n%s\n", nom, attendu, lire());
}
static void vrai(const char *nom, int c) { g_total++; if (c) g_ok++; else printf("ECHEC %s\n", nom); }
static void taper(const char *s) { for (; *s; s++) { if (*s == '\n') texte_entree(&t); else texte_taper(&t, (unsigned char)*s); } }

static char *module(const char *nom, void *d) {
    (void)d;
    const char *s = "# Notes\n\nfonction interne(a):\n    retourne a\n\n# Joue une note\nfonction note(nom duree):\n    retourne 1\nfonction _cache(x):\n    retourne x\n";
    return strcmp(nom, "son") ? NULL : strdup(s);
}
static char *classes(const char *s) {
    static char r[512];
    u16 u[256];
    uint8_t c[256];
    int n = (int)strlen(s);
    for (int i = 0; i < n; i++) u[i] = (unsigned char)s[i];
    texte_colorer(u, n, c);
    for (int i = 0; i < n; i++) r[i] = ".kT9#fcmo"[c[i]];
    r[n] = 0;
    return r;
}
static void couleur(const char *s, const char *attendu) {
    g_total++;
    if (!strcmp(classes(s), attendu)) g_ok++; else printf("ECHEC couleur\n  %s\n  %s\n  %s\n", s, classes(s), attendu);
}

int main(void) {
    poser("|"); taper("si x alors:\naffiche \"a\"\nretourne 1\nfin");
    verifier("retrait automatique", "si x alors:\n    affiche \"a\"\n    retourne 1\nfin|");
    poser("|"); taper("f(\"a\")"); verifier("paires", "f(\"a\")|");
    poser("|"); taper("(\""); texte_effacer(&t, 0, 0); verifier("paire effacee", "(|)");
    poser("|"); taper("# l'eau (a"); verifier("commentaire sans paire", "# l'eau (a|");
    poser("|"); taper("\"l'eau\""); verifier("apostrophe dans un texte", "\"l'eau\"|");
    poser("|"); taper("f\"{x}\""); verifier("texte a trous", "f\"{x}\"|");
    poser("a ^mot| b"); taper("\""); verifier("entourer", "a \"^mot|\" b");
    poser("l = [|]"); taper("\n"); verifier("crochets", "l = [\n    |\n]");
    poser("a ^b\nc| d"); taper("x"); verifier("remplacer", "a x| d");

    poser("|"); taper("bonjour"); vrai("annuler", texte_annuler(&t)); verifier("annuler un mot", "|");
    texte_retablir(&t); verifier("retablir", "bonjour|");
    taper(" toi"); texte_annuler(&t); texte_annuler(&t); verifier("annuler par mot", "bonjour|");
    poser("ab|"); texte_enregistre(&t); vrai("propre", !texte_modifie(&t)); taper("c"); vrai("modifie", texte_modifie(&t));
    texte_annuler(&t); vrai("propre apres annulation", !texte_modifie(&t));
    taper("d"); texte_annuler(&t); taper("e"); vrai("branche perdue", texte_modifie(&t));

    poser("^a\n\n  b|"); texte_tabulation(&t, 0); verifier("decaler", "^    a\n\n      b|");
    texte_tabulation(&t, 1); texte_tabulation(&t, 1); verifier("recaler", "^a\n\nb|");
    poser("ab|"); texte_tabulation(&t, 0); verifier("tabulation", "ab  |");
    poser("        |x"); texte_effacer(&t, 0, 0); verifier("retrait efface", "    |x");
    poser("un deux|"); texte_effacer(&t, 0, 1); verifier("effacer un mot", "un |");
    poser("  ^a\n    b|"); texte_commenter(&t); verifier("commenter", "  # ^a\n  #   b|");
    texte_commenter(&t); verifier("decommenter", "  ^a\n    b|");
    texte_annuler(&t); texte_annuler(&t); verifier("tout annuler", "  ^a\n    b|");
    poser("a\nb|\nc"); texte_dupliquer(&t); verifier("dupliquer", "a\nb\nb|\nc");
    poser("a\nb|\nc"); texte_bouger_lignes(&t, -1); verifier("monter", "b|\na\nc");
    texte_bouger_lignes(&t, 1); texte_bouger_lignes(&t, 1); verifier("descendre", "a\nc\nb|");
    texte_bouger_lignes(&t, 1); verifier("au bout", "a\nc\nb|");
    poser("a\nb|\nc"); texte_supprimer_lignes(&t); verifier("supprimer", "a\nc|");
    texte_supprimer_lignes(&t); texte_supprimer_lignes(&t); verifier("tout supprimer", "|");
    poser("longue ligne|\nx\nautre ligne"); texte_deplacer(&t, D_BAS, 0, 0, 1); texte_deplacer(&t, D_BAS, 0, 0, 1); verifier("colonne gardee", "longue ligne\nx\nautre ligne|");
    poser("    abc|"); texte_deplacer(&t, D_DEBUT, 0, 0, 1); verifier("debut", "    |abc"); texte_deplacer(&t, D_DEBUT, 0, 0, 1); verifier("debut 2", "|    abc");
    poser("un deux(|x"); texte_deplacer(&t, D_GAUCHE, 1, 1, 1); verifier("mot a gauche", "un deux|(^x");
    poser("ab un_mot| c"); texte_choisir_mot(&t, t.curseur); verifier("double-clic", "ab ^un_mot| c");

    Pos a, b;
    poser("f(a, [1, \")\"])|"); vrai("paire", texte_paire(&t, t.curseur, &a, &b) && b.c == 1);
    poser("|(a"); vrai("sans paire", !texte_paire(&t, t.curseur, &a, &b));
    poser("Abc abc\nABC|"); u16 m[] = {'a', 'b', 'c'};
    vrai("chercher", texte_chercher(&t, m, 3, t.curseur, 1, 0, &a, &b) && a.l == 0 && a.c == 0);
    vrai("casse", texte_chercher(&t, m, 3, (Pos){0, 0}, 1, 1, &a, &b) && a.c == 4);
    vrai("precedent", texte_chercher(&t, m, 3, (Pos){0, 4}, -1, 0, &a, &b) && a.c == 0);
    vrai("remplacer tout", texte_remplacer_tout(&t, m, 3, m, 1, 0) == 3); texte_placer(&t, (Pos){0, 0}, 0); verifier("remplace", "|a a\na");
    texte_annuler(&t); texte_placer(&t, (Pos){0, 0}, 0); verifier("en une fois", "|Abc abc\nABC");
    { u16 r[] = {'\n', m[0], m[1], m[2]}; texte_charger(&t, m, 3); vrai("remplacer par le motif", texte_remplacer_tout(&t, m, 3, r, 4, 0) == 1 && t.nb == 2); }

    couleur("soit x = 3.5 # oui", "kkkk...o.999.#####");
    couleur("affiche f\"a {x + 1}\" vrai", "kkkkkkk.TTTTo..o.9oT.cccc");
    couleur("importe son", "kkkkkkk.mmm");
    couleur("son.note('do' 1)", "mmm.ffff.TTTT.9.");
    couleur("f\"{d['a']}\"", "TTo..TTT.oT");
    couleur("\"a\\n\"", "TTccT");

    Proposition p[300];
    int d, n, arg;
    poser("importe son\nson.|"); n = texte_proposer(&t, "son math", module, NULL, p, 300, &d);
    vrai("module", n == 2 && !strcmp(p[1].nom, "note") && !strcmp(p[1].detail, "(nom duree)  Joue une note"));
    poser("importe son\nson.no|"); n = texte_proposer(&t, "son math", module, NULL, p, 300, &d); texte_accepter(&t, &p[0], d); verifier("accepter", "importe son\nson.note(|)");
    n = texte_signature(&t, module, NULL, p, &arg); vrai("signature", n && arg == 0 && !strcmp(p[0].nom, "note"));
    taper("\"do\" 1"); vrai("argument", texte_signature(&t, module, NULL, p, &arg) && arg == 1);
    poser("importe m|"); n = texte_proposer(&t, "math son", module, NULL, p, 300, &d); vrai("importe", n == 1 && !strcmp(p[0].nom, "math"));
    poser("soit compteur = 1\ncom|"); n = texte_proposer(&t, "", module, NULL, p, 300, &d); vrai("variable", n == 2 && !strcmp(p[0].nom, "compteur"));
    poser("fonction aire(rayon):\n    retourne ra|"); n = texte_proposer(&t, "", module, NULL, p, 300, &d); vrai("parametre", n == 1 && !strcmp(p[0].nom, "rayon"));
    poser("affiche \"com|\""); vrai("rien dans un texte", !texte_proposer(&t, "", module, NULL, p, 300, &d));
    poser("si|"); texte_proposer(&t, "", module, NULL, p, 300, &d); vrai("mot cle", !strcmp(p[0].nom, "sinon"));

    Repere r[10];
    poser("classe A:\n    fonction b(soi):\n        rien\nfonction c():\n    rien");
    vrai("plan", texte_plan(&t, r, 10) == 3 && r[0].classe && r[1].niveau == 1 && !strcmp(r[2].nom, "c") && r[2].ligne == 3);
    ecrire("a\r\nb\tc"); u16 *s = texte_tout(&t, t.crlf, &n); vrai("fins de ligne", t.crlf && n == 9 && s[1] == '\r'); free(s);

    /* au hasard : tout annuler rend le document de depart, tout retablir la fin */
    srand(7);
    for (int essai = 0; essai < 300; essai++) {
        poser("si a alors:\n    b(1)\n\nfin|"); texte_enregistre(&t);
        for (int i = 0; i < 120; i++) {
            int x = rand() % 16;
            Pos q = {rand() % (t.nb + 1), rand() % 12};
            if (x < 5) texte_taper(&t, (u16)"ab (\"'[]:#\\{} "[rand() % 14]);
            else if (x == 5) texte_entree(&t);
            else if (x == 6) texte_tabulation(&t, rand() % 2);
            else if (x < 9) texte_effacer(&t, rand() % 2, rand() % 2);
            else if (x < 11) texte_placer(&t, q, rand() % 2);
            else if (x == 11) texte_commenter(&t);
            else if (x == 12) texte_bouger_lignes(&t, rand() % 2 ? 1 : -1);
            else if (x == 13) texte_dupliquer(&t);
            else if (x == 14) texte_deplacer(&t, rand() % 6, rand() % 2, rand() % 2, 1 + rand() % 3);
            else if (rand() % 3 == 0) texte_supprimer_lignes(&t); else if (rand() % 2) texte_annuler(&t); else texte_retablir(&t);
            texte_proposer(&t, "a b", module, NULL, p, 300, &d); texte_signature(&t, module, NULL, p, &arg); texte_paire(&t, t.curseur, &a, &b);
        }
        while (texte_retablir(&t)) {}
        char fin[8192]; texte_placer(&t, (Pos){0, 0}, 0); strcpy(fin, lire());
        while (texte_annuler(&t)) {}
        texte_placer(&t, (Pos){0, 0}, 0);
        if (strcmp(lire(), "|si a alors:\n    b(1)\n\nfin")) { vrai("annulation au hasard", 0); break; }
        while (texte_retablir(&t)) {}
        texte_placer(&t, (Pos){0, 0}, 0);
        if (strcmp(lire(), fin)) { vrai("retablissement au hasard", 0); break; }
    }
    texte_liberer(&t);
    printf("Editeur : %d/%d verifications reussies\n", g_ok, g_total);
    return g_ok != g_total;
}
