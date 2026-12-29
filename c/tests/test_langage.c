#include "aide.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *source, *attendu; } Cas;

static const Cas REUSSITES[] = {
    {"affiche \"couleur #ff0000\" # commentaire\n",
     "couleur #ff0000\n"},
    {"soit l = [\n  1, # un\n  2\n]\naffiche l\nsoit d = {\n    \"a\": 1,\n    \"b\": 2,\n}\naffiche d[\"b\"] + longueur(\n  l)\n",
     "[1 2]\n4\n"},
    {"﻿affiche 1\r\naffiche 2\r\n",
     "1\n2\n"},
    {"soit prénom = \"Zoé\"\naffiche prénom\n",
     "Zoé\n"},
    {"affiche \"a\\tb\"\n\t# commentaire apres une tabulation\naffiche 1\n",
     "a\tb\n1\n"},
    {"affiche 1.5e3 2e-2\n",
     "1500 0.02\n"},
    {"fonction max(a b):\n    retourne \"a moi\"\naffiche max(1 2)\nimporte math\naffiche math.max(1 2)\n",
     "a moi\n2\n"},
    {"importe texte\naffiche texte(5) + \"!\"\naffiche texte.inverse(\"abc\")\n",
     "5!\ncba\n"},
    {"soit x = 1\nfonction f():\n    pour i de 1 jusqua 2 alors:\n        affiche x\n        si i == 1 alors:\n            soit x = 5\n            affiche x\nf()\n",
     "1\n5\n1\n"},
    {"soit x = 1\nfonction ext():\n    fonction g():\n        retourne x\n    affiche g()\n    soit x = 2\n    affiche g()\next()\n",
     "1\n2\n"},
    {"soit essaie = 1\nsoit attrape = 2\nessaie = essaie + attrape\naffiche essaie\n",
     "3\n"},
    {"soit m = \"été\"\naffiche longueur(m) m[0] m[-1]\npour chaque c dans m alors:\n    affiche c\n",
     "3 é é\né\nt\né\n"},
    {"soit t = \"été日à\"\nsoit r = \"\"\npour i de 0 jusqua longueur(t) - 1 alors:\n    r = t[i] + r\naffiche r t[3] t[1] t[-1] t[0]\n",
     "à日été 日 t à é\n"},
    {"soit fs = []\npour i de 1 jusqua 3 alors:\n    soit w = i\n    fonction g(x):\n        w = w + x\n        retourne w * i\n    ajoute(fs, g)\npour chaque h dans fs alors:\n    affiche h(1) h(1)\n",
     "2 3\n6 8\n12 15\n"},
    {"classe Animal:\n    fonction creer(soi nom):\n        soi.nom = nom\n        soi.cris = 0\n    fonction parler(soi bruit):\n        soi.cris += 1\n        retourne soi.nom + \" fait \" + bruit\nclasse Chat(Animal):\n    fonction creer(soi nom couleur):\n        Animal.creer(soi nom)\n        soi.couleur = couleur\n    fonction miauler(soi):\n        retourne soi.parler(\"miaou\")\nsoit c = Chat(\"Mimi\" \"noir\")\naffiche c.miauler() c.miauler() c.cris c.couleur\nsoit d = Chat(\"Zoé\" \"gris\")\nd.nom = \"Zoe\"\nd.ami = c\nd.ami.nom = \"Moustache\"\naffiche d.nom d.cris c.nom c == d.ami c == d type(c) type(Chat) c Chat\nsoit f = c.miauler\nessaie:\n    f()\nattrape e:\n    affiche e\n",
     "Mimi fait miaou Mimi fait miaou 2 noir\nZoe 0 Moustache vrai faux objet classe <objet Chat> <classe Chat>\nla fonction 'miauler' attend 1 argument(s), recu 0\n"},
    {"classe Vide:\n    fonction rien_du_tout(soi):\n        retourne soi\nsoit v = Vide()\naffiche v.rien_du_tout() == v\npour chaque k dans [1 2 3 4] alors:\n    essaie:\n        si k == 1 alors:\n            Vide(1)\n        si k == 2 alors:\n            affiche v.absent\n        si k == 3 alors:\n            v.rien_du_tout(5)\n        si k == 4 alors:\n            v.x += 1\n    attrape e:\n        affiche e\nsoit classe = 3\nclasse = classe + 1\naffiche classe\n",
     "vrai\nla classe Vide n'a pas de fonction 'creer' : elle n'attend aucun argument\ncet objet Vide n'a pas de 'absent'\nla fonction 'rien_du_tout' attend 0 argument(s) en plus de l'objet, recu 1\ncet objet Vide n'a pas de 'x'\n4\n"},
    {"importe texte\naffiche texte.majuscules(\"été œuvre\") texte.minuscules(\"ÉTÉ\") texte.inverse(\"été!\") texte.position(\"été\" \"é\") texte.sous_texte(\"été\" 1 3)\n",
     "ÉTÉ ŒUVRE été !été 0 té\n"},
    {"affiche 1234567.89 0.1 + 0.2 1.0\n",
     "1234567.89 0.3 1\n"},
    {"affiche 9007199254740993 > 9007199254740992\n",
     "vrai\n"},
    {"affiche (-7) % 3 7 % (-3) (0 - 9223372036854775807 - 1) % (-1) 5.5 % 2\n",
     "2 -2 0 1.5\n"},
    {"pour x de 0 jusqua 0.3 pas 0.1 alors:\n    affiche x\npour i de 3 jusqua 1 pas -1 alors:\n    affiche i\n",
     "0\n0.1\n0.2\n0.3\n3\n2\n1\n"},
    {"affiche puissance(2 62) puissance(2 -1) puissance(-3 3) puissance(2.0 100) > 1\n",
     "4611686018427387904 0.5 -27 vrai\n"},
    {"affiche entier(\"42\") entier(\"-3.9\") nombre(\" 2.5 \") entier(vrai)\n",
     "42 -3 2.5 1\n"},
    {"soit x = 10\nx += 5\nx -= 3\nx *= 2\nx /= 4\nx %= 4\naffiche x\nsoit l = [1 2]\nl[0] += 9\naffiche l\nsoit t = \"a\"\nt += \"b\"\naffiche t\n",
     "2\n[10 2]\nab\n"},
    {"soit n = 0\nfonction i():\n    n += 1\n    retourne 0\nsoit l = [1]\nl[i()] += 1\naffiche l n\n",
     "[2] 1\n"},
    {"soit d = {\"a\": 1, \"b\": [1 2]}\nd[\"c\"] = vrai\nd[\"a\"] += 1\naffiche d\naffiche longueur(d) cles(d) valeurs(d)\naffiche contient(d \"a\") obtenir(d \"z\" 0) retire(d \"a\") contient(d \"a\")\npour chaque k dans d alors:\n    affiche k d[k]\n",
     "{a: 2, b: [1 2], c: vrai}\n3 [a b c] [2 [1 2] vrai]\nvrai 0 2 faux\nb [1 2]\nc vrai\n"},
    {"soit d = {}\npour i de 1 jusqua 5000 alors:\n    d[i] = i * i\npour i de 1 jusqua 4990 alors:\n    retire(d i)\nd[\"fin\"] = 0\naffiche longueur(d) d[4991] cles(d)[-1]\n",
     "11 24910081 fin\n"},
    {"affiche {\"a\": 1, \"b\": 2} == {\"b\": 2, \"a\": 1} {\"a\": 1} == {\"a\": 2} {} == {}\nsi {} alors:\n    affiche \"non\"\n",
     "vrai faux vrai\n"},
    {"soit nom = \"Awa\"\nsoit d = {\"k\": 3}\naffiche f\"Bonjour {nom}, {1 + 2} {d[\"k\"]} {{x}} \\\"q\\\"\"\naffiche f\"\"\naffiche \"{nom}\"\n",
     "Bonjour Awa, 3 3 {x} \"q\"\n\n{nom}\n"},
    {"essaie:\n    affiche 1 / 0\nattrape e:\n    affiche \"erreur:\" e\naffiche \"suite\"\n",
     "erreur: division par zero\nsuite\n"},
    {"fonction f(n):\n    essaie:\n        si n == 0 alors:\n            leve(\"fond\")\n        retourne f(n - 1)\n    attrape e:\n        leve(e + \"!\")\nessaie:\n    f(3)\nattrape e:\n    affiche e\n",
     "fond!!!!\n"},
    {"fonction f():\n    essaie:\n        retourne 1\n    attrape:\n        retourne 2\npour i de 1 jusqua 3 alors:\n    essaie:\n        si i == 2 alors:\n            continue\n        affiche i f()\n    attrape:\n        affiche \"non\"\n",
     "1 1\n3 1\n"},
    {"fonction r(n):\n    retourne r(n + 1)\nessaie:\n    r(0)\nattrape e:\n    affiche contient(e \"recursion\")\naffiche \"vivant\"\n",
     "vrai\nvivant\n"},
    {"soit l = [1]\najoute(l l)\naffiche l\nsoit d = {}\nd[\"d\"] = d\naffiche d\n",
     "[1 [...]]\n{d: {...}}\n"},
    {"affiche \"abc\" < \"abd\" \"b\" > \"a\" trier([3 1.5 2]) trier([\"b\" \"a\"]) type({}) type(1)\n",
     "vrai vrai [1.5 2 3] [a b] dictionnaire entier\n"},
    {"affiche \"ab\" * 3 longueur(\"x\" * 0)\naffiche arguments()\n",
     "ababab 0\n[]\n"},
    {"soit l = []\nfonction creer(n):\n    fonction lire():\n        retourne texte(n) + \"!\"\n    retourne lire\npour i de 1 jusqua 300 alors:\n    ajoute(l creer(i))\nsoit f = l[41]\naffiche f()\n",
     "42!\n"},
    {"soit t = \"\"\npour i de 1 jusqua 300000 alors:\n    soit l = [i \"valeur\" [i]]\n    t = texte(i) + \"x\"\naffiche t\n",
     "300000x\n"},
    {"soit a = 0\npour i de 1 jusqua 5 alors:\n    a = alea()\n    si a < 0 ou a >= 1 alors:\n        affiche \"non\"\n    si alea_entier(3 3) != 3 alors:\n        affiche \"non\"\naffiche \"ok\"\n",
     "ok\n"},
};

static const Cas ERREURS[] = {
    {"affiche 9223372036854775807 + 1\n", "trop grand"},
    {"affiche 9223372036854775807 * 2\n", "trop grand"},
    {"affiche 99999999999999999999\n", "trop grand"},
    {"affiche puissance(10 19)\n", "trop grand"},
    {"affiche entier(\"abc\")\n", "impossible de convertir \"abc\""},
    {"affiche nombre(\"12abc\")\n", "impossible de convertir \"12abc\""},
    {"affiche entier(1e30)\n", "trop grand"},
    {"affiche \"abc\" * 4000000000000000000\n", "texte trop long"},
    {"fonction r():\n    retourne r()\nr()\n", "recursion infinie"},
    {"soit l = [1]\najoute(l l)\nsoit m = [1]\najoute(m m)\naffiche l == m\n", "se contient"},
    {"soit compteur = 1\naffiche conteur\n", "vouliez-vous dire 'compteur'"},
    {"affiche longeur(\"a\")\n", "vouliez-vous dire 'longueur'"},
    {"fonction f():\n    retourne 1 / 0\nf()\n", "    2 | retourne 1 / 0\n  dans 'f', appelee ligne 3\n"},
    {"importe math\naffiche math.racine(-1)\n", "Erreur ligne 2: racine() d'un nombre negatif\n    2 | affiche"},
    {"affiche {\"a\": 1}[\"b\"]\n", "cle absente du dictionnaire: 'b'"},
    {"affiche {[1]: 1}\n", "cle de dictionnaire"},
    {"affiche (1\n+ 2\n", "Erreur ligne 1: '(' jamais ferme"},
    {"affiche [1)\n", "']' attendu mais ')' trouve"},
    {"affiche f\"{1\n", "accolade non fermee"},
    {"affiche f\"a}\"\n", "isolee"},
    {"affiche f\"{}\"\n", "accolades vides"},
    {"affiche f\"{1 2}\"\n", "une seule expression"},
    {"arrete\n", "hors d'une boucle"},
    {"essaie:\n    affiche 1\naffiche 2\n", "'attrape' attendu"},
    {"leve(\"stop net\")\n", "Erreur ligne 1: stop net"},
    {"affiche “bonjour”\n", "guillemet typographique"},
    {"affiche \"a\" < 1\n", "recu texte et entier"},
    {"affiche lire_fichier(\"/tmp\")\n", "pas un dossier"},
    {"soit t = \"abc\"\nt[0] = \"x\"\n", "ne se modifie pas"},
    {"fonction f(a a):\n    retourne a\n", "meme nom"},
};

static void test_cas(void) {
    for (size_t i = 0; i < sizeof(REUSSITES) / sizeof(REUSSITES[0]); i++) {
        ResultatExecution r = executer_script(REUSSITES[i].source, NULL);
        verifier_egal_str_impl(r.sortie, REUSSITES[i].attendu, REUSSITES[i].source, (int)i);
        verifier_impl(r.code_sortie == 0, "code de sortie 0", REUSSITES[i].source, (int)i);
        executer_script_liberer(r);
    }
    for (size_t i = 0; i < sizeof(ERREURS) / sizeof(ERREURS[0]); i++) {
        ResultatExecution r = executer_script(ERREURS[i].source, NULL);
        verifier_contient_impl(r.sortie, ERREURS[i].attendu, ERREURS[i].source, (int)i);
        verifier_impl(r.code_sortie == 1, "code de sortie 1", ERREURS[i].source, (int)i);
        executer_script_liberer(r);
    }
}

/* Source faite de 'n' repetitions d'un motif, entre un debut et une fin. */
static ResultatExecution executer_repetition(const char *debut, const char *motif, int n, const char *fin) {
    size_t m = strlen(motif), taille = strlen(debut);
    char *source = malloc(taille + m * (size_t)n + strlen(fin) + 1);
    strcpy(source, debut);
    for (int i = 0; i < n; i++, taille += m) memcpy(source + taille, motif, m);
    strcpy(source + taille, fin);
    ResultatExecution r = executer_script(source, NULL);
    free(source);
    return r;
}

static void test_sources_demesurees(void) {
    ResultatExecution r = executer_repetition("soit ", "a", 600, " = 1\naffiche 2\n");
    VERIFIER_EGAL_STR(r.sortie, "2\n");
    executer_script_liberer(r);

    r = executer_repetition("affiche longueur(\"", "x", 10000, "\")\n");
    VERIFIER_EGAL_STR(r.sortie, "10000\n");
    executer_script_liberer(r);

    r = executer_repetition("affiche ", "9", 300, "\n");
    VERIFIER_CONTIENT(r.sortie, "trop grand");
    executer_script_liberer(r);

    r = executer_repetition("affiche ", "(", 1000000, "\n");
    VERIFIER(r.code_sortie == 1);
    executer_script_liberer(r);

    r = executer_repetition("affiche ", "-", 3000000, "1\n");
    VERIFIER_CONTIENT(r.sortie, "imbriques");
    executer_script_liberer(r);

    char *source = malloc(300 * 310 + 64);
    size_t n = 0;
    for (int i = 0; i < 300; i++) n += (size_t)sprintf(source + n, "%*ssi vrai alors:\n", i, "");
    sprintf(source + n, "%*saffiche \"fond\"\n", 300, "");
    r = executer_script(source, NULL);
    VERIFIER_EGAL_STR(r.sortie, "fond\n");
    executer_script_liberer(r);
    free(source);
}

static void test_demande_garde_les_zeros(void) {
    const char *source = "demande a\naffiche type(a) a\n";
    static const Cas saisies[] = {
        {"0612345678\n", "texte 0612345678\n"}, {"+237699000000\n", "texte +237699000000\n"},
        {"12\n", "entier 12\n"}, {"-0.5\n", "reel -0.5\n"}, {"0\n", "entier 0\n"}, {"0x10\n", "texte 0x10\n"},
    };
    for (size_t i = 0; i < sizeof(saisies) / sizeof(saisies[0]); i++) {
        ResultatExecution r = executer_script(source, saisies[i].source);
        verifier_egal_str_impl(r.sortie, saisies[i].attendu, __FILE__, __LINE__);
        executer_script_liberer(r);
    }
}

static char *commande(const char *ligne) {
    static char sortie[4096];
    FILE *p = popen(ligne, "r");
    size_t n = fread(sortie, 1, sizeof(sortie) - 1, p);
    sortie[n] = '\0';
    pclose(p);
    return sortie;
}

static void test_console(void) {
    char *s = commande("printf 'soit x = 2\nx + 1\n1 / 0\nfonction f(a):\n    retourne a * x\n\nf(21)\n[1,\n2]\nquitter\n' | ../easylang --console 2>&1");
    VERIFIER_CONTIENT(s, ">>> 3\n");
    VERIFIER_CONTIENT(s, "division par zero");
    VERIFIER_CONTIENT(s, "42\n");
    VERIFIER_CONTIENT(s, "[1 2]\n");
}

static void test_arguments(void) {
    char *s = commande("printf 'affiche arguments()\n' > /tmp/easylang_args.elg; ../easylang /tmp/easylang_args.elg un 'deux trois' 2>&1; rm -f /tmp/easylang_args.elg");
    VERIFIER_EGAL_STR(s, "[un deux trois]\n");
}

void executer_tests_langage(void) {
    test_cas();
    test_sources_demesurees();
    test_demande_garde_les_zeros();
    test_console();
    test_arguments();
}
