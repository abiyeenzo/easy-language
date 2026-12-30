#include "interpreteur.h"
#include "interne.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "analyseur.h"
#include "conseil.h"
#include "erreur.h"
#include "lexer.h"
#include "memoire.h"
#include "paquet.h"
#include "symbole.h"
#include "utf8.h"
#include "bibliotheque_index.h"
#include "natifs_gui.h"
#include "natifs_math.h"
#include "natifs_os.h"
#include "natifs_reseau.h"
#include "natifs_temps.h"
#include "natifs_texte.h"
#include "natifs_web.h"
#include "natifs_json.h"
#include "natifs_dessin.h"
#include "natifs_son.h"
#include "util.h"

static HookInstruction hook_avant_instruction;

static Resultat executer_bloc(Noeud **instructions, int n, Environnement *env);
static Valeur evaluer(Noeud *expr, Environnement *env);

#define erreur_execution erreur_lever

static Resultat resultat_normal(void) {
    Resultat r; r.statut = STATUT_NORMAL; r.valeur = valeur_rien(); return r;
}

/* ------------------------------------------------------------------ */
/* modules (importe ... comme ...)                                     */

typedef struct { char *chemin; Valeur module; } EntreeCacheModule;

static char g_dossier_actuel[4096] = ".";
static EntreeCacheModule *g_cache_modules = NULL;
static int g_nb_modules_charges = 0;
static char **g_modules_en_cours = NULL;
static char **g_dossiers_precedents = NULL; /* a retablir apres chaque module en cours */
static int g_nb_modules_en_cours = 0;

void interpreteur_definir_dossier(const char *dossier) {
    snprintf(g_dossier_actuel, sizeof(g_dossier_actuel), "%s", dossier);
}

/* snprintf tronque proprement (toujours termine par '\0') si un chemin
   depasse 4096 caracteres ; GCC ne peut pas le prouver statiquement d'ou
   l'avertissement desactive ici localement. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
static void joindre_chemin(char *dehors, size_t taille, const char *dossier, const char *relatif) {
    int absolu = relatif[0] == '/' || relatif[0] == '\\' ||
                 (isalpha((unsigned char)relatif[0]) && relatif[1] == ':');
    if (absolu) snprintf(dehors, taille, "%s", relatif);
    else snprintf(dehors, taille, "%s/%s", dossier, relatif);
}
#pragma GCC diagnostic pop

static int chercher_module(const char *chemin, Valeur *dehors) {
    for (int i = 0; i < g_nb_modules_charges; i++) {
        if (strcmp(g_cache_modules[i].chemin, chemin) == 0) { *dehors = g_cache_modules[i].module; return 1; }
    }
    return 0;
}

static void enregistrer_module(const char *chemin, Valeur module) {
    g_cache_modules = memoire_reallouer(g_cache_modules, sizeof(EntreeCacheModule) * (size_t)(g_nb_modules_charges + 1));
    g_cache_modules[g_nb_modules_charges].chemin = memoire_dupliquer(chemin);
    g_cache_modules[g_nb_modules_charges].module = module;
    g_nb_modules_charges++;
}

static int module_en_cours_de_chargement(const char *chemin) {
    for (int i = 0; i < g_nb_modules_en_cours; i++) {
        if (strcmp(g_modules_en_cours[i], chemin) == 0) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* fonctions utilisateur                                              */

/* Les arguments doivent etre sur la pile des racines, ou deja atteignables. */
static int pour_machine(void) { return !hook_avant_instruction; }

/* Arguments en g_racines[base], suivis d'aucune valeur encore utile. f doit
   etre atteignable autrement : ses variables exterieures en dependent. */
static Valeur appeler_sur_place(FonctionVal *f, int base, int nb_args, int ligne) {
    if (nb_args != f->nb_parametres) {
        erreur_levee_f(ligne, "la fonction '%s' attend %d argument(s), recu %d", f->nom, f->nb_parametres, nb_args);
    }
    pile_verifier(ligne);
    Appel appel = { f->nom, ligne, g_source, g_appels };
    g_appels = &appel;
    g_source = f->source;
    Resultat r;
    Code *code = pour_machine() ? machine_code_fonction(f->noeud) : NULL;
    if (code) {
        r = machine_executer(code, f->env_definition, base, nb_args, ligne);
    } else {
        Environnement *env_appel = environnement_creer(f->env_definition);
        for (int i = 0; i < nb_args; i++) environnement_ajouter(env_appel, f->parametres[i], g_racines[base + i]);
        r = executer_bloc(f->bloc, f->nb_instructions, env_appel);
        environnement_detruire(env_appel);
    }
    g_source = appel.source;
    g_appels = appel.precedent;
    return r.statut == STATUT_RETOURNE ? r.valeur : valeur_rien();
}

static Valeur appeler_fonction(FonctionVal *f, const Valeur *args, int nb_args, int ligne) {
    int racines = g_nb_racines;
    Valeur v;
    v.type = V_FONCTION;
    v.comme.fonction = f;
    racine_pousser(v);
    for (int i = 0; i < nb_args; i++) racine_pousser(args[i]);
    v = appeler_sur_place(f, racines + 1, nb_args, ligne);
    g_nb_racines = racines;
    return v;
}

/* ------------------------------------------------------------------ */
/* fonctions natives                                                  */

static int indice_reel(Valeur index, size_t taille, int ligne) {
    if (!valeur_est_nombre(index)) erreur_levee_f(ligne, "index invalide : un nombre est attendu, pas %s", valeur_nom_type(index));
    double d = valeur_comme_reel(index);
    if (!(d > -4e9 && d < 4e9)) erreur_execution(ligne, "index hors limites");
    long long i = (long long)d;
    if (i < 0) i += (long long)taille;
    if (i < 0 || i >= (long long)taille) {
        erreur_levee_f(ligne, "index hors limites : %lld pour %llu element(s)", (long long)d, (unsigned long long)taille);
    }
    return (int)i;
}

static Valeur caractere_a(Valeur texte, int indice) {
    Texte *t = texte_entete(texte.comme.texte);
    size_t debut = texte_decalage(t, (size_t)indice);
    int32_t code;
    return valeur_texte_n(t->donnees + debut, (size_t)utf8_lire(t->donnees + debut, t->octets - debut, &code));
}

void exiger_cle(Valeur cle, int ligne) {
    if (!dico_cle_valide(cle)) {
        erreur_levee_f(ligne, "une cle de dictionnaire est un texte, un entier ou un booleen, pas %s", valeur_nom_type(cle));
    }
}

/* Lit un nombre ecrit en decimal, espaces autour toleres. 0 si autre chose. */
static int lire_nombre_texte(const char *s, Valeur *dehors) {
    while (isspace((unsigned char)*s)) s++;
    const char *p = s;
    int64_t n = 0;
    while (isdigit((unsigned char)*p) && p - s < 18) n = n * 10 + (*p++ - '0');
    if (p > s && !*p) { *dehors = valeur_entier(n); return 1; }
    p = s;
    if (*p == '-' || *p == '+') p++;
    int chiffres = 0, reel = 0;
    while (isdigit((unsigned char)*p)) { p++; chiffres++; }
    if (*p == '.') { reel = 1; p++; while (isdigit((unsigned char)*p)) { p++; chiffres++; } }
    if (!chiffres) return 0;
    if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '-' || *p == '+') p++;
        if (!isdigit((unsigned char)*p)) return 0;
        while (isdigit((unsigned char)*p)) p++;
        reel = 1;
    }
    while (isspace((unsigned char)*p)) p++;
    if (*p) return 0;
    if (!reel) {
        errno = 0;
        n = strtoll(s, NULL, 10);
        if (errno == ERANGE) return 0;
        *dehors = valeur_entier(n);
        return 1;
    }
    *dehors = valeur_reel(strtod(s, NULL));
    return 1;
}

int64_t interpreteur_reel_vers_entier(double d, int ligne) {
    if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0)) erreur_execution(ligne, "nombre trop grand pour un entier");
    return (int64_t)d;
}

static void exiger_nb(const char *nom, int recu, int attendu, int ligne) {
    if (recu != attendu) erreur_levee_f(ligne, "'%s' attend %d argument%s, recu %d", nom, attendu, attendu > 1 ? "s" : "", recu);
}

/* Tri fusion : stable, et sans pire cas quadratique. */
static void trier(Valeur *v, Valeur *tampon, int n) {
    if (n < 2) return;
    int m = n / 2;
    trier(v, tampon, m);
    trier(v + m, tampon, n - m);
    memcpy(tampon, v, sizeof(Valeur) * (size_t)m);
    int i = 0, j = m, k = 0;
    while (i < m && j < n) v[k++] = valeur_comparer(v[j], tampon[i]) < 0 ? v[j++] : tampon[i++];
    while (i < m) v[k++] = tampon[i++];
}

static int g_nb_arguments_script = 0;
static char **g_arguments_script = NULL;

void interpreteur_definir_arguments(int nb, char **arguments) {
    g_nb_arguments_script = nb;
    g_arguments_script = arguments;
}

/* Meme ordre que l'enumeration de interne.h. */
static const char *NATIFS_COEUR[] = {
    "longueur", "entier", "nombre", "texte", "ajoute", "retire", "contient",
    "cles", "valeurs", "obtenir", "trier", "type", "leve", "arguments",
};
#define NB_NATIFS_COEUR (sizeof(NATIFS_COEUR) / sizeof(NATIFS_COEUR[0]))

static int est_native(const char *nom) {
    for (size_t i = 0; i < NB_NATIFS_COEUR; i++) {
        if (strcmp(nom, NATIFS_COEUR[i]) == 0) return 1;
    }
    return 0;
}

static Valeur appeler_native(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (NOM_EST(nom, "longueur")) {
        exiger_nb(nom, nb_args, 1, ligne);
        if (args[0].type == V_TEXTE) return valeur_entier((int64_t)texte_entete(args[0].comme.texte)->caracteres);
        if (args[0].type == V_LISTE) return valeur_entier(args[0].comme.liste->compte);
        if (args[0].type == V_DICO) return valeur_entier(args[0].comme.dico->compte);
        erreur_levee_f(ligne, "longueur() ne s'applique pas a cette valeur (%s)", valeur_nom_type(args[0]));
    }
    if (NOM_EST(nom, "entier") || NOM_EST(nom, "nombre")) {
        int vers_entier = nom[0] == 'e';
        exiger_nb(nom, nb_args, 1, ligne);
        Valeur v = args[0];
        if (v.type == V_BOOLEEN) return valeur_entier(v.comme.booleen);
        if (v.type == V_TEXTE && !lire_nombre_texte(v.comme.texte, &v)) {
            erreur_levee_f(ligne, "impossible de convertir \"%.60s\" en %s", args[0].comme.texte, nom);
        }
        if (!valeur_est_nombre(v)) erreur_levee_f(ligne, "impossible de convertir en %s (%s)", nom, valeur_nom_type(v));
        if (vers_entier && v.type == V_REEL) return valeur_entier(interpreteur_reel_vers_entier(v.comme.reel, ligne));
        return v;
    }
    if (NOM_EST(nom, "texte")) {
        exiger_nb(nom, nb_args, 1, ligne);
        if (args[0].type == V_TEXTE) return args[0];
        char *s = valeur_formater(args[0]);
        Valeur v = valeur_texte(s);
        free(s);
        return v;
    }
    if (NOM_EST(nom, "ajoute")) {
        exiger_nb(nom, nb_args, 2, ligne);
        if (args[0].type != V_LISTE) erreur_execution(ligne, "ajoute() attend une liste");
        liste_ajoute(args[0].comme.liste, args[1]);
        return valeur_rien();
    }
    if (NOM_EST(nom, "retire")) {
        exiger_nb(nom, nb_args, 2, ligne);
        if (args[0].type == V_DICO) {
            Valeur retiree;
            exiger_cle(args[1], ligne);
            if (dico_retirer(args[0].comme.dico, args[1], &retiree)) return retiree;
            char *cle = valeur_formater(args[1]);
            char court[80];
            snprintf(court, sizeof(court), "%s", cle);
            free(cle);
            erreur_levee_f(ligne, "cle absente du dictionnaire: '%s'", court);
        }
        if (args[0].type != V_LISTE) erreur_execution(ligne, "retire() attend une liste ou un dictionnaire");
        Liste *l = args[0].comme.liste;
        int i = indice_reel(args[1], (size_t)l->compte, ligne);
        return liste_retirer(l, i);
    }
    if (NOM_EST(nom, "contient")) {
        exiger_nb(nom, nb_args, 2, ligne);
        if (args[0].type == V_LISTE) {
            Liste *l = args[0].comme.liste;
            for (int i = 0; i < l->compte; i++) {
                if (valeur_egales(l->elements[i], args[1])) return valeur_booleen(1);
            }
            return valeur_booleen(0);
        }
        if (args[0].type == V_DICO) {
            return valeur_booleen(dico_cle_valide(args[1]) && dico_chercher(args[0].comme.dico, args[1]) != NULL);
        }
        if (args[0].type == V_TEXTE && args[1].type == V_TEXTE) {
            return valeur_booleen(strstr(args[0].comme.texte, args[1].comme.texte) != NULL);
        }
        erreur_execution(ligne, "contient() attend une liste, un dictionnaire ou un texte");
    }
    if (NOM_EST(nom, "cles") || NOM_EST(nom, "valeurs")) {
        exiger_nb(nom, nb_args, 1, ligne);
        if (args[0].type != V_DICO) erreur_levee_f(ligne, "%s() attend un dictionnaire", nom);
        Dico *d = args[0].comme.dico;
        Valeur l = valeur_liste_vide();
        for (int i = 0; i < d->utilisees; i++) {
            if (d->entrees[i].presente) liste_ajoute(l.comme.liste, nom[0] == 'c' ? d->entrees[i].cle : d->entrees[i].valeur);
        }
        return l;
    }
    if (NOM_EST(nom, "obtenir")) {
        exiger_nb(nom, nb_args, 3, ligne);
        if (args[0].type != V_DICO) erreur_execution(ligne, "obtenir() attend un dictionnaire, une cle et une valeur par defaut");
        exiger_cle(args[1], ligne);
        Valeur *v = dico_chercher(args[0].comme.dico, args[1]);
        return v ? *v : args[2];
    }
    if (NOM_EST(nom, "trier")) {
        exiger_nb(nom, nb_args, 1, ligne);
        if (args[0].type != V_LISTE) erreur_execution(ligne, "trier() attend une liste");
        Liste *source = args[0].comme.liste;
        for (int i = 0; i < source->compte; i++) {
            Valeur v = source->elements[i];
            int comparable = source->elements[0].type == V_TEXTE ? v.type == V_TEXTE : valeur_est_nombre(v);
            if (!comparable) erreur_execution(ligne, "trier() attend une liste de nombres ou une liste de textes");
        }
        Valeur l = valeur_liste_vide();
        if (!source->compte) return l;
        liste_reserver(l.comme.liste, source->compte);
        memcpy(l.comme.liste->elements, source->elements, sizeof(Valeur) * (size_t)source->compte);
        l.comme.liste->compte = source->compte;
        Valeur *tampon = memoire_allouer(sizeof(Valeur) * (size_t)(source->compte / 2 + 1));
        trier(l.comme.liste->elements, tampon, source->compte);
        free(tampon);
        return l;
    }
    if (NOM_EST(nom, "type")) {
        exiger_nb(nom, nb_args, 1, ligne);
        return valeur_texte(valeur_nom_type(args[0]));
    }
    if (NOM_EST(nom, "leve")) {
        exiger_nb(nom, nb_args, 1, ligne);
        char *s = valeur_formater(args[0]);
        char msg[512];
        snprintf(msg, sizeof(msg), "%s", s);
        free(s);
        erreur_execution(ligne, msg);
    }
    if (NOM_EST(nom, "arguments")) {
        exiger_nb(nom, nb_args, 0, ligne);
        Valeur l = valeur_liste_vide();
        for (int i = 0; i < g_nb_arguments_script; i++) liste_ajoute(l.comme.liste, valeur_texte(g_arguments_script[i]));
        return l;
    }
    return valeur_rien();
}

typedef enum {
    NATIF_AUCUN = 0,
    NATIF_CORE,
    NATIF_MATH,
    NATIF_OS,
    NATIF_RESEAU,
    NATIF_GUI,
    NATIF_DESSIN,
    NATIF_SON,
    NATIF_TEXTE,
    NATIF_TEMPS,
    NATIF_WEB, NATIF_JSON,
} GroupeNatif;

/* Retenu sur le symbole : chaque nom n'est cherche qu'une fois. */
static GroupeNatif groupe_natif(const char *nom) {
    Symbole *s = symbole_de(nom);
    if (s->natif < 0) {
        s->natif = est_native(nom) ? NATIF_CORE
                 : natifs_math_est(nom) ? NATIF_MATH
                 : natifs_os_est(nom) ? NATIF_OS
                 : natifs_reseau_est(nom) ? NATIF_RESEAU
                 : natifs_gui_est(nom) ? NATIF_GUI
                 : natifs_dessin_est(nom) ? NATIF_DESSIN
                 : natifs_son_est(nom) ? NATIF_SON
                 : natifs_texte_est(nom) ? NATIF_TEXTE
                 : natifs_temps_est(nom) ? NATIF_TEMPS
                 : natifs_web_est(nom) ? NATIF_WEB
                 : natifs_json_est(nom) ? NATIF_JSON
                 : NATIF_AUCUN;
    }
    return (GroupeNatif)s->natif;
}

static int g_protege = 0;

void interpreteur_proteger(void) {
    g_protege = 1;
    g_memoire_max = MEMOIRE_PROTEGEE;
}

/* Tout ce qui n'est pas dans cette liste est refuse. */
static int permis_en_protege(GroupeNatif groupe, const char *nom) {
    switch (groupe) {
        case NATIF_CORE: case NATIF_MATH: case NATIF_TEXTE: case NATIF_TEMPS: case NATIF_GUI: case NATIF_JSON: return 1;
        case NATIF_OS: return strcmp(nom, "horodatage") == 0 || strcmp(nom, "dormir") == 0;
        case NATIF_WEB: return strcmp(nom, "web_echapper") == 0;
        case NATIF_DESSIN: return strcmp(nom, "dessin_charger") != 0 && strcmp(nom, "dessin_enregistrer") != 0;
        case NATIF_SON: return strcmp(nom, "son_charger") != 0;
        default: return 0;
    }
}

int interpreteur_acces(const char *nom) {
    nom = symbole_interner(nom, strlen(nom));
    GroupeNatif groupe = groupe_natif(nom);
    if (groupe == NATIF_AUCUN || permis_en_protege(groupe, nom)) return 0;
    return groupe == NATIF_WEB || groupe == NATIF_RESEAU ? ACCES_INTERNET : ACCES_FICHIERS;
}

static Valeur executer_native(GroupeNatif groupe, const char *nom, Valeur *args, int nb, int ligne) {
    if (g_protege && !permis_en_protege(groupe, nom)) {
        erreur_levee_f(ligne, "'%s' est interdit en mode protege", nom);
    }
    for (int i = 0; i < nb; i++) texte_partager(args[i]);
    switch (groupe) {
        case NATIF_CORE: return appeler_native(nom, args, nb, ligne);
        case NATIF_MATH: return natifs_math_appeler(nom, args, nb, ligne);
        case NATIF_OS: return natifs_os_appeler(nom, args, nb, ligne);
        case NATIF_RESEAU: return natifs_reseau_appeler(nom, args, nb, ligne);
        case NATIF_GUI: return natifs_gui_appeler(nom, args, nb, ligne);
        case NATIF_DESSIN: return natifs_dessin_appeler(nom, args, nb, ligne);
        case NATIF_SON: return natifs_son_appeler(nom, args, nb, ligne);
        case NATIF_TEXTE: return natifs_texte_appeler(nom, args, nb, ligne);
        case NATIF_TEMPS: return natifs_temps_appeler(nom, args, nb, ligne);
        case NATIF_WEB: return natifs_web_appeler(nom, args, nb, ligne);
        case NATIF_JSON: return natifs_json_appeler(nom, args, nb, ligne);
        case NATIF_AUCUN: break;
    }
    return valeur_rien();
}

/* ------------------------------------------------------------------ */
/* suggestions                                                        */

static int distance(const char *a, const char *b) {
    int la = (int)strlen(a), lb = (int)strlen(b);
    if (la > 40 || lb > 40 || abs(la - lb) > 2) return 99;
    int ligne[42];
    for (int j = 0; j <= lb; j++) ligne[j] = j;
    for (int i = 1; i <= la; i++) {
        int diagonale = ligne[0];
        ligne[0] = i;
        for (int j = 1; j <= lb; j++) {
            int haut = ligne[j];
            int cout = diagonale + (a[i - 1] != b[j - 1]);
            if (haut + 1 < cout) cout = haut + 1;
            if (ligne[j - 1] + 1 < cout) cout = ligne[j - 1] + 1;
            ligne[j] = cout;
            diagonale = haut;
        }
    }
    return ligne[lb];
}

static void proposer(const char *nom, const char *candidat, const char **meilleur, int *score) {
    int d = distance(nom, candidat);
    if (d < *score) { *score = d; *meilleur = candidat; }
}

_Noreturn void nom_inconnu(const char *debut, const char *nom, Environnement *env, int ligne) {
    const char *francais = conseil_mot(nom, strlen(nom));
    if (francais) erreur_levee_f(ligne, "%s: '%.100s' (en Easy Language, on ecrit '%s')", debut, nom, francais);
    const char *meilleur = NULL;
    int score = strlen(nom) <= 3 ? 2 : 3;
    for (Environnement *e = env; e; e = e->parent) {
        for (int i = 0; i < e->compte; i++) proposer(nom, e->noms[i], &meilleur, &score);
    }
    for (size_t i = 0; i < NB_NATIFS_COEUR; i++) proposer(nom, NATIFS_COEUR[i], &meilleur, &score);
    if (meilleur) erreur_levee_f(ligne, "%s: '%.100s' (vouliez-vous dire '%.100s' ?)", debut, nom, meilleur);
    erreur_levee_f(ligne, "%s: '%.200s'", debut, nom);
}

/* ------------------------------------------------------------------ */
/* evaluation d'expressions                                           */

static void verifier_nombres(Valeur a, Valeur b, const char *op, int ligne) {
    if (!valeur_est_nombre(a) || !valeur_est_nombre(b)) {
        erreur_levee_f(ligne, "l'operateur '%s' attend des nombres (recu %s et %s)", op, valeur_nom_type(a), valeur_nom_type(b));
    }
}

_Noreturn static void debordement(int ligne) {
    erreur_execution(ligne, "resultat trop grand pour un entier (convertir en reel, par exemple x * 1.0)");
}


static Valeur repeter_texte(Valeur texte, int64_t fois, int ligne) {
    size_t n = texte_entete(texte.comme.texte)->octets;
    if (fois <= 0 || n == 0) return valeur_texte("");
    if ((uint64_t)fois > memoire_tampon_max() / n) erreur_execution(ligne, "texte trop long");
    size_t total = n * (size_t)fois;
    char *r = memoire_allouer(total);
    for (size_t i = 0; i < total; i += n) memcpy(r + i, texte.comme.texte, n);
    Valeur v = valeur_texte_n(r, total);
    free(r);
    return v;
}

static Valeur concatener_texte(Valeur g, Valeur d) {
    char *lg = g.type == V_TEXTE ? NULL : valeur_formater(g);
    char *ld = d.type == V_TEXTE ? NULL : valeur_formater(d);
    const char *a = lg ? lg : g.comme.texte, *b = ld ? ld : d.comme.texte;
    size_t na = lg ? strlen(lg) : texte_entete(a)->octets, nb = ld ? strlen(ld) : texte_entete(b)->octets;
    Valeur v = valeur_texte_concat(a, na, lg ? utf8_compter(a, na) : texte_entete(a)->caracteres,
                                   b, nb, ld ? utf8_compter(b, nb) : texte_entete(b)->caracteres);
    free(lg);
    free(ld);
    return v;
}

static int comparer(Valeur g, Valeur d, Operateur op, int ligne) {
    static const char *const noms[] = {"<", ">", "<=", ">="};
    if (!(g.type == V_TEXTE && d.type == V_TEXTE)) verifier_nombres(g, d, noms[op - OP_INF], ligne);
    if (g.type == V_REEL || d.type == V_REEL) { /* NaN : toute comparaison est fausse */
        double x = valeur_comme_reel(g), y = valeur_comme_reel(d);
        return op == OP_INF ? x < y : op == OP_SUP ? x > y : op == OP_INF_EGAL ? x <= y : x >= y;
    }
    int c = valeur_comparer(g, d);
    return op == OP_INF ? c < 0 : op == OP_SUP ? c > 0 : op == OP_INF_EGAL ? c <= 0 : c >= 0;
}

Valeur appliquer(Operateur op, Valeur g, Valeur d, int ligne) {
    int entiers = g.type == V_ENTIER && d.type == V_ENTIER;
    long long r;
    switch (op) {
        case OP_PLUS:
            if (entiers) {
                if (__builtin_add_overflow((long long)g.comme.entier, (long long)d.comme.entier, &r)) debordement(ligne);
                return valeur_entier(r);
            }
            if (g.type == V_LISTE && d.type == V_LISTE) {
                Valeur l = valeur_liste_vide();
                const Liste *x = g.comme.liste, *y = d.comme.liste;
                if (x->compte > INT32_MAX - y->compte) erreur_execution(ligne, "liste trop grande");
                if (x->compte + y->compte == 0) return l;
                liste_reserver(l.comme.liste, x->compte + y->compte);
                if (x->compte) memcpy(l.comme.liste->elements, x->elements, sizeof(Valeur) * (size_t)x->compte);
                if (y->compte) memcpy(l.comme.liste->elements + x->compte, y->elements, sizeof(Valeur) * (size_t)y->compte);
                l.comme.liste->compte = x->compte + y->compte;
                return l;
            }
            if (g.type == V_TEXTE || d.type == V_TEXTE) return concatener_texte(g, d);
            verifier_nombres(g, d, "+", ligne);
            return valeur_reel(valeur_comme_reel(g) + valeur_comme_reel(d));

        case OP_MOINS:
            if (entiers) {
                if (__builtin_sub_overflow((long long)g.comme.entier, (long long)d.comme.entier, &r)) debordement(ligne);
                return valeur_entier(r);
            }
            verifier_nombres(g, d, "-", ligne);
            return valeur_reel(valeur_comme_reel(g) - valeur_comme_reel(d));

        case OP_FOIS:
            if (entiers) {
                if (__builtin_mul_overflow((long long)g.comme.entier, (long long)d.comme.entier, &r)) debordement(ligne);
                return valeur_entier(r);
            }
            if (g.type == V_TEXTE && d.type == V_ENTIER) return repeter_texte(g, d.comme.entier, ligne);
            verifier_nombres(g, d, "*", ligne);
            return valeur_reel(valeur_comme_reel(g) * valeur_comme_reel(d));

        case OP_DIVISE:
            verifier_nombres(g, d, "/", ligne);
            if (valeur_comme_reel(d) == 0.0) erreur_execution(ligne, "division par zero");
            return valeur_reel(valeur_comme_reel(g) / valeur_comme_reel(d));

        case OP_MODULO: {
            verifier_nombres(g, d, "%", ligne);
            if (valeur_comme_reel(d) == 0.0) erreur_execution(ligne, "division par zero");
            /* le resultat prend le signe du diviseur, entiers comme reels */
            if (entiers) {
                if (d.comme.entier == -1) return valeur_entier(0);
                r = g.comme.entier % d.comme.entier;
                if (r != 0 && (r < 0) != (d.comme.entier < 0)) r += d.comme.entier;
                return valeur_entier(r);
            }
            double y = valeur_comme_reel(d), m = fmod(valeur_comme_reel(g), y);
            if (m != 0.0 && (m < 0) != (y < 0)) m += y;
            return valeur_reel(m);
        }

        case OP_EGAL: return valeur_booleen(valeur_egales(g, d));
        case OP_DIFFERENT: return valeur_booleen(!valeur_egales(g, d));
        case OP_INF: case OP_SUP: case OP_INF_EGAL: case OP_SUP_EGAL: return valeur_booleen(comparer(g, d, op, ligne));
        default: break;
    }
    erreur_execution(ligne, "operateur binaire inconnu");
}

Valeur oppose(Valeur v, int ligne) {
    if (v.type == V_REEL) return valeur_reel(-v.comme.reel);
    if (v.type != V_ENTIER) erreur_levee_f(ligne, "impossible d'appliquer '-' a cette valeur (%s)", valeur_nom_type(v));
    if (v.comme.entier == INT64_MIN) debordement(ligne);
    return valeur_entier(-v.comme.entier);
}

static Valeur evaluer_binaire(Noeud *n, Environnement *env) {
    pile_verifier(n->ligne);
    Valeur g = evaluer(n->gauche, env);
    if (n->operateur == OP_ET) return valeur_est_vraie(g) ? evaluer(n->droite, env) : g;
    if (n->operateur == OP_OU) return valeur_est_vraie(g) ? g : evaluer(n->droite, env);
    int base = g_nb_racines;
    if (g.type >= V_TEXTE) racine_pousser(g);
    Valeur d = evaluer(n->droite, env);
    g_nb_racines = base;
    if (g.type == V_ENTIER && d.type == V_ENTIER) {
        int64_t x = g.comme.entier, y = d.comme.entier, z;
        switch (n->operateur) {
            case OP_PLUS: if (!__builtin_add_overflow(x, y, &z)) return valeur_entier(z); break;
            case OP_MOINS: if (!__builtin_sub_overflow(x, y, &z)) return valeur_entier(z); break;
            case OP_FOIS: if (!__builtin_mul_overflow(x, y, &z)) return valeur_entier(z); break;
            case OP_INF: return valeur_booleen(x < y);
            case OP_SUP: return valeur_booleen(x > y);
            case OP_INF_EGAL: return valeur_booleen(x <= y);
            case OP_SUP_EGAL: return valeur_booleen(x >= y);
            case OP_EGAL: return valeur_booleen(x == y);
            case OP_DIFFERENT: return valeur_booleen(x != y);
            default: break;
        }
    }
    return appliquer(n->operateur, g, d, n->ligne);
}

Valeur lire_index(Valeur conteneur, Valeur index, int ligne) {
    if (conteneur.type == V_LISTE) {
        return conteneur.comme.liste->elements[indice_reel(index, (size_t)conteneur.comme.liste->compte, ligne)];
    }
    if (conteneur.type == V_DICO) {
        exiger_cle(index, ligne);
        Valeur *v = dico_chercher(conteneur.comme.dico, index);
        if (v) return *v;
        char court[80], *cle = valeur_formater(index);
        snprintf(court, sizeof(court), "%s", cle);
        free(cle);
        erreur_levee_f(ligne, "cle absente du dictionnaire: '%s'", court);
    }
    if (conteneur.type == V_TEXTE) {
        return caractere_a(conteneur, indice_reel(index, texte_entete(conteneur.comme.texte)->caracteres, ligne));
    }
    erreur_levee_f(ligne, "impossible d'indexer cette valeur (%s)", valeur_nom_type(conteneur));
}

static Valeur creer_fonction(Noeud *n, Environnement *env) {
    FonctionVal *f = memoire_objet(O_FONCTION, sizeof(FonctionVal));
    f->noeud = n;
    f->nom = n->nom;
    f->parametres = n->parametres;
    f->nb_parametres = n->nb_parametres;
    f->bloc = n->bloc;
    f->nb_instructions = n->nb_bloc;
    f->env_definition = env;
    f->source = g_source;
    environnement_capturer(env);
    Valeur v;
    v.type = V_FONCTION;
    v.comme.fonction = f;
    return v;
}

static Valeur construire_objet(Classe *c, int place, int nb, int ligne);

/* Une fonction du script l'emporte sur un natif du meme nom. Si aucun
   fichier ne declare ce nom, inutile de la chercher. */
int appel_cherche_nom(Noeud *n) {
    return !n->natif_force && (groupe_natif(n->nom) == NATIF_AUCUN || symbole_de(n->nom)->declarations > 0);
}

/* Rang du natif de base appele, ou -1 si n appelle autre chose. */
int appel_coeur(Noeud *n) {
    if (appel_cherche_nom(n) || groupe_natif(n->nom) != NATIF_CORE) return -1;
    for (int i = 0; i < (int)NB_NATIFS_COEUR; i++) if (strcmp(n->nom, NATIFS_COEUR[i]) == 0) return i;
    return -1;
}

/* Fonction qui ne fait que transmettre ses arguments a un natif, comme celles
   de la bibliotheque standard. */
Noeud *fonction_enveloppe(Noeud *f) {
    if (f->nb_bloc != 1 || f->bloc[0]->type != N_RETOURNE) return NULL;
    Noeud *n = f->bloc[0]->expression;
    if (!n || n->type != N_APPEL || !n->natif_force || n->nb_enfants != f->nb_parametres || appel_inconnu(n)) return NULL;
    for (int i = 0; i < n->nb_enfants; i++) {
        if (n->enfants[i]->type != N_VARIABLE || n->enfants[i]->nom != f->parametres[i]) return NULL;
        for (int k = i + 1; k < n->nb_enfants; k++) if (f->parametres[k] == f->parametres[i]) return NULL;
    }
    return n;
}

Valeur appeler_enveloppe(FonctionVal *f, Noeud *natif, int base, int ligne) {
    Appel appel = { f->nom, ligne, g_source, g_appels };
    g_appels = &appel;
    g_source = f->source;
    g_ligne = natif->ligne;
    Valeur v = executer_native(groupe_natif(natif->nom), natif->nom, g_racines + base, natif->nb_enfants, natif->ligne);
    g_source = appel.source;
    g_appels = appel.precedent;
    return v;
}

int appel_inconnu(Noeud *n) { return groupe_natif(n->nom) == NATIF_AUCUN; }

Valeur appeler_nom(Noeud *n, Valeur *cible, int base, Environnement *env) {
    if (cible && cible->type == V_FONCTION) {
        g_racines[base] = *cible;
        return appeler_sur_place(cible->comme.fonction, base + 1, n->nb_enfants, n->ligne);
    }
    if (cible && cible->type == V_CLASSE) {
        g_racines[base] = *cible;
        return construire_objet(cible->comme.classe, base, n->nb_enfants, n->ligne);
    }
    GroupeNatif groupe = groupe_natif(n->nom);
    if (groupe != NATIF_AUCUN) return executer_native(groupe, n->nom, g_racines + base + 1, n->nb_enfants, n->ligne);
    if (cible) erreur_levee_f(n->ligne, "'%.200s' n'est pas une fonction", n->nom);
    nom_inconnu("fonction inconnue", n->nom, env, n->ligne);
}

static Valeur evaluer_appel(Noeud *n, Environnement *env) {
    int base = g_nb_racines;
    racine_pousser(valeur_rien()); /* place de la fonction, ou de l'objet cree */
    for (int i = 0; i < n->nb_enfants; i++) racine_pousser(evaluer(n->enfants[i], env));
    Valeur *cible = appel_cherche_nom(n) ? environnement_chercher_cache(env, n->nom, &n->cache_niveau, &n->cache_indice) : NULL;
    Valeur resultat = appeler_nom(n, cible, base, env);
    g_nb_racines = base;
    return resultat;
}

/* Champ d'un objet. Les objets d'une classe rangent souvent leurs champs dans
   le meme ordre : on regarde d'abord la place trouvee la fois precedente. */
static inline Valeur *champ_retenu(Instance *o, Noeud *n) {
    Membres *m = &o->champs;
    if ((unsigned)n->cache_indice < (unsigned)m->compte && m->noms[n->cache_indice] == n->nom) return &m->valeurs[n->cache_indice];
    Valeur *v = membres_chercher(m, n->nom);
    if (v) n->cache_indice = (int)(v - m->valeurs);
    return v;
}

Valeur membre_de(Valeur cible, Noeud *n) {
    if (cible.type == V_OBJET) {
        Valeur *v = champ_retenu(cible.comme.instance, n);
        if (!v) v = classe_methode(cible.comme.instance->classe, n->nom);
        if (!v) erreur_levee_f(n->ligne, "cet objet %.100s n'a pas de '%.100s'", cible.comme.instance->classe->nom, n->nom);
        return *v;
    }
    if (cible.type == V_CLASSE) {
        Valeur *v = classe_methode(cible.comme.classe, n->nom);
        if (!v) erreur_levee_f(n->ligne, "la classe %.100s n'a pas de fonction '%.100s'", cible.comme.classe->nom, n->nom);
        return *v;
    }
    if (cible.type != V_MODULE) erreur_levee_f(n->ligne, "impossible d'acceder a '%.100s': ce n'est pas un module (%s)", n->nom, valeur_nom_type(cible));
    Environnement *env = cible.comme.module->environnement;
    Valeur *v;
    if ((unsigned)n->cache_indice < (unsigned)env->compte && env->noms[n->cache_indice] == n->nom) {
        v = &env->valeurs[n->cache_indice];
    } else {
        v = environnement_chercher(env, n->nom);
        if (v) n->cache_indice = (int)(v - env->valeurs);
    }
    if (!v) erreur_levee_f(n->ligne, "le module '%.100s' n'exporte pas '%.100s'", cible.comme.module->nom, n->nom);
    texte_partager(*v);
    return *v;
}

static Valeur lire_membre(Noeud *n, Environnement *env) { return membre_de(evaluer(n->cible, env), n); }

static void exiger_arguments_methode(FonctionVal *f, int nb, int ligne) {
    if (nb == f->nb_parametres) return;
    erreur_levee_f(ligne, "la fonction '%s' attend %d argument(s) en plus de l'objet, recu %d", f->nom, f->nb_parametres - 1, nb - 1);
}

/* g_racines[place] est libre et recoit l'objet ; ses arguments le suivent. */
static Valeur construire_objet(Classe *c, int place, int nb, int ligne) {
    static const char *creer = NULL;
    if (!creer) creer = symbole_interner("creer", 5);
    Valeur o = g_racines[place] = valeur_instance(c);
    Valeur *f = classe_methode(c, creer);
    if (f) {
        /* copie des arguments : 'creer' peut remplacer sa variable soi */
        exiger_arguments_methode(f->comme.fonction, nb + 1, ligne);
        appeler_fonction(f->comme.fonction, g_racines + place, nb + 1, ligne);
    } else if (nb > 0) erreur_levee_f(ligne, "la classe %.100s n'a pas de fonction 'creer' : elle n'attend aucun argument", c->nom);
    return o;
}

void appel_membre_preparer(Noeud *n, int base) {
    Valeur cible = g_racines[base];
    int methode = cible.type == V_OBJET && !champ_retenu(cible.comme.instance, n);
    Valeur *f = methode ? classe_methode(cible.comme.instance->classe, n->nom) : NULL;
    g_racines[base + 1] = f ? *f : membre_de(cible, n);
    g_racines[base + 2] = methode ? cible : valeur_rien();
}

Valeur appeler_membre_pret(Noeud *n, int base) {
    Valeur f = g_racines[base + 1];
    if (f.type == V_CLASSE) {
        g_racines[base + 2] = f;
        return construire_objet(f.comme.classe, base + 2, n->nb_enfants, n->ligne);
    }
    if (f.type != V_FONCTION) erreur_levee_f(n->ligne, "'%.200s' n'est pas une fonction", n->nom);
    if (g_racines[base + 2].type != V_OBJET) return appeler_sur_place(f.comme.fonction, base + 3, n->nb_enfants, n->ligne);
    exiger_arguments_methode(f.comme.fonction, n->nb_enfants + 1, n->ligne);
    return appeler_sur_place(f.comme.fonction, base + 2, n->nb_enfants + 1, n->ligne);
}

static Valeur appeler_membre(Noeud *n, Environnement *env) {
    int base = g_nb_racines;
    racine_pousser(evaluer(n->cible, env));
    racine_pousser(valeur_rien());
    racine_pousser(valeur_rien());
    appel_membre_preparer(n, base);
    for (int i = 0; i < n->nb_enfants; i++) racine_pousser(evaluer(n->enfants[i], env));
    Valeur r = appeler_membre_pret(n, base);
    g_nb_racines = base;
    return r;
}

void ecrire_membre(Valeur cible, Valeur v, Noeud *n) {
    if (cible.type != V_OBJET) erreur_levee_f(n->ligne, "impossible de changer '%.100s' : ce n'est pas un objet (%s)", n->nom, valeur_nom_type(cible));
    texte_partager(v);
    Valeur *champ = champ_retenu(cible.comme.instance, n);
    if (champ) *champ = v;
    else membres_definir(&cible.comme.instance->champs, n->nom, v);
}

static void affecter_membre(Noeud *n, Environnement *env) {
    int base = g_nb_racines;
    Valeur cible = evaluer(n->cible, env);
    if (cible.type != V_OBJET) ecrire_membre(cible, valeur_rien(), n);
    racine_pousser(cible);
    Valeur ancienne = valeur_rien();
    if (n->composee) {
        ancienne = membre_de(cible, n);
        racine_pousser(ancienne);
    }
    Valeur v = evaluer(n->expression, env);
    if (n->composee) v = appliquer(n->operateur, ancienne, v, n->ligne);
    g_nb_racines = base;
    ecrire_membre(cible, v, n);
}

static void definir_classe(Noeud *n, Environnement *env) {
    Classe *parent = NULL;
    if (n->expression) {
        Valeur p = evaluer(n->expression, env);
        if (p.type != V_CLASSE) erreur_levee_f(n->ligne, "la classe parente doit etre une classe, pas %s", valeur_nom_type(p));
        parent = p.comme.classe;
    }
    Valeur v = valeur_classe(n->nom, parent);
    environnement_definir(env, n->nom, v);
    for (int i = 0; i < n->nb_bloc; i++) membres_definir(&v.comme.classe->methodes, n->bloc[i]->nom, creer_fonction(n->bloc[i], env));
}

static Valeur evaluer(Noeud *n, Environnement *env) {
    switch (n->type) {
        case N_LITTERAL_ENTIER: return valeur_entier(n->entier);
        case N_LITTERAL_REEL: return valeur_reel(n->reel);
        case N_LITTERAL_TEXTE: return n->constante;
        case N_LITTERAL_BOOLEEN: return valeur_booleen(n->booleen);
        case N_LITTERAL_RIEN: return valeur_rien();

        case N_VARIABLE: {
            Valeur *v = environnement_chercher_cache(env, n->nom, &n->cache_niveau, &n->cache_indice);
            if (!v) nom_inconnu("variable inconnue", n->nom, env, n->ligne);
            texte_partager(*v);
            return *v;
        }

        case N_UNAIRE: {
            Valeur v = evaluer(n->expression, env);
            if (n->operateur == OP_NON) return valeur_booleen(!valeur_est_vraie(v));
            return oppose(v, n->ligne);
        }

        case N_BINAIRE: return evaluer_binaire(n, env);

        case N_LISTE: {
            Valeur v = valeur_liste_vide();
            int base = g_nb_racines;
            racine_pousser(v);
            for (int i = 0; i < n->nb_enfants; i++) liste_ajoute(v.comme.liste, evaluer(n->enfants[i], env));
            g_nb_racines = base;
            return v;
        }

        case N_DICO: {
            Valeur v = valeur_dico_vide();
            int base = g_nb_racines;
            racine_pousser(v);
            for (int i = 0; i < n->nb_enfants; i += 2) {
                Valeur cle = evaluer(n->enfants[i], env);
                exiger_cle(cle, n->enfants[i]->ligne);
                racine_pousser(cle);
                Valeur valeur = evaluer(n->enfants[i + 1], env);
                g_nb_racines--;
                dico_definir(v.comme.dico, cle, valeur);
            }
            g_nb_racines = base;
            return v;
        }

        case N_TEXTE_F: {
            int base = g_nb_racines;
            Valeur v = valeur_texte("");
            for (int i = 0; i < n->nb_enfants; i++) {
                racine_pousser(v);
                Valeur morceau = evaluer(n->enfants[i], env);
                g_nb_racines = base;
                v = concatener_texte(v, morceau);
            }
            return v;
        }

        case N_INDEXATION: {
            int base = g_nb_racines;
            Valeur conteneur = evaluer(n->cible, env);
            racine_pousser(conteneur);
            Valeur index = evaluer(n->index, env);
            g_nb_racines = base;
            return lire_index(conteneur, index, n->ligne);
        }

        case N_APPEL: return evaluer_appel(n, env);
        case N_ACCES_MEMBRE: return lire_membre(n, env);

        case N_APPEL_METHODE: return appeler_membre(n, env);

        default: erreur_execution(n->ligne, "noeud d'expression inconnu");
    }
}

/* Dossier contenant l'executable en cours (pas le script), calcule une
   seule fois : sert de point de depart pour localiser la bibliotheque
   standard, independamment de l'endroit d'ou le script est lance. */
static const char *dossier_executable_cache(void) {
    static char dossier[4096] = "";
    static int calcule = 0;
    if (!calcule) {
        obtenir_dossier_executable(dossier, sizeof(dossier));
        calcule = 1;
    }
    return dossier;
}

/* Resout "importe nom" (sans chemin) vers le fichier .elg correspondant
   de la bibliotheque standard. Essaie d'abord bibliotheque/ juste a cote
   de l'executable (mise en page de la distribution : zip portable,
   installateur, ou dist_windows/ genere par la CI), puis un niveau
   au-dessus (mise en page du depot en developpement : les executables
   sont compiles dans c/, bibliotheque/ est a la racine du depot).
   snprintf tronque proprement (toujours termine par '\0') si un chemin
   depasse 4096 caracteres ; GCC ne peut pas le prouver statiquement d'ou
   l'avertissement desactive ici localement (meme situation que
   joindre_chemin plus haut). */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
static void resoudre_bibliotheque_systeme(char *dehors, size_t taille, const char *nom) {
    const char *dossier_exe = dossier_executable_cache();
    snprintf(dehors, taille, "%s/bibliotheque/%s.elg", dossier_exe, nom);
    FILE *test = ouvrir_fichier(dehors, "rb");
    if (test) { fclose(test); return; }
    snprintf(dehors, taille, "%s/../bibliotheque/%s.elg", dossier_exe, nom);
}

/* Un programme protege n'importe que ce qui est livre avec lui. */
static int import_local(const char *nom) {
    size_t n = strlen(nom);
    if (n < 5 || strcmp(nom + n - 4, ".elg") != 0 || nom[0] == '/' || strpbrk(nom, "\\:")) return 0;
    for (const char *p = nom; p; p = strchr(p, '/')) {
        if (*p == '/') p++;
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == '\0')) return 0;
    }
    return 1;
}

void interpreteur_chemin_module(char *dehors, size_t taille, const char *dossier, const char *nom, int systeme, int ligne) {
    if (!systeme) { joindre_chemin(dehors, taille, dossier, nom); return; }
    if (!bibliotheque_index_connu(nom)) {
        char liste[256] = "";
        for (int i = 0; i < BIBLIOTHEQUE_INDEX_COMPTE; i++) {
            size_t k = strlen(liste);
            snprintf(liste + k, sizeof(liste) - k, "%s%s", i ? ", " : "", BIBLIOTHEQUE_INDEX[i].nom);
        }
        erreur_levee_f(ligne, "bibliotheque standard inconnue: '%.200s' (disponibles: %s)", nom, liste);
    }
    if (paquet_actif()) snprintf(dehors, taille, PAQUET_SYSTEME "%s", nom);
    else resoudre_bibliotheque_systeme(dehors, taille, nom);
}

static void executer_importation(Noeud *n, Environnement *env) {
    char chemin_absolu[4096];
    if (g_protege && !n->importation_systeme && !import_local(n->texte)) {
        erreur_levee_f(n->ligne, "importer '%.200s' est interdit en mode protege", n->texte);
    }
    interpreteur_chemin_module(chemin_absolu, sizeof(chemin_absolu), g_dossier_actuel, n->texte, n->importation_systeme, n->ligne);

    const char *alias = n->nom;
    if (!alias) {
        const char *sep1 = strrchr(n->texte, '/');
        const char *sep2 = strrchr(n->texte, '\\');
        const char *base = (sep2 && (!sep1 || sep2 > sep1)) ? sep2 : sep1;
        base = base ? base + 1 : n->texte;
        size_t longueur = strlen(base);
        const char *point = strrchr(base, '.');
        if (point) longueur = (size_t)(point - base);
        alias = symbole_interner(base, longueur);
        symbole_de(alias)->declarations++;
    }

    Valeur module_existant;
    if (chercher_module(chemin_absolu, &module_existant)) {
        environnement_definir(env, alias, module_existant);
        return;
    }

    if (module_en_cours_de_chargement(chemin_absolu)) {
        char msg[300];
        snprintf(msg, sizeof(msg), "import circulaire detecte: '%s'", n->texte);
        erreur_execution(n->ligne, msg);
    }

    char *texte = paquet_actif() ? paquet_lire(chemin_absolu) : lire_fichier_complet(chemin_absolu, NULL);
    if (!texte) erreur_levee_f(n->ligne, "impossible d'importer '%.300s'", n->texte);

    Appel appel = { NULL, n->ligne, g_source, g_appels };
    g_appels = &appel;
    g_source = source_creer(n->texte, texte, n->importation_systeme);
    Noeud *programme_module = analyseur_analyser(lexer_tokeniser(texte));
    Environnement *env_module = environnement_creer_permanent();

    char *dossier_precedent = memoire_dupliquer(g_dossier_actuel);
    g_dossiers_precedents = memoire_reallouer(g_dossiers_precedents, sizeof(char *) * (size_t)(g_nb_modules_en_cours + 1));
    g_dossiers_precedents[g_nb_modules_en_cours] = dossier_precedent;
    obtenir_dossier(g_dossier_actuel, sizeof(g_dossier_actuel), chemin_absolu);
    g_modules_en_cours = memoire_reallouer(g_modules_en_cours, sizeof(char *) * (size_t)(g_nb_modules_en_cours + 1));
    g_modules_en_cours[g_nb_modules_en_cours++] = memoire_dupliquer(chemin_absolu);

    pile_verifier(n->ligne);
    executer_bloc(programme_module->instructions, programme_module->nb_instructions, env_module);

    free(g_modules_en_cours[--g_nb_modules_en_cours]);
    snprintf(g_dossier_actuel, sizeof(g_dossier_actuel), "%s", dossier_precedent);
    free(dossier_precedent);
    g_source = appel.source;
    g_appels = appel.precedent;

    ModuleVal *m = memoire_allouer(sizeof(ModuleVal));
    m->nom = alias;
    m->environnement = env_module;
    Valeur v = valeur_module(m);

    enregistrer_module(chemin_absolu, v);
    environnement_definir(env, alias, v);
}
#pragma GCC diagnostic pop

/* ------------------------------------------------------------------ */
/* execution d'instructions                                           */


void interpreteur_definir_hook(HookInstruction hook) {
    hook_avant_instruction = hook;
}

/* ------------------------------------------------------------------ */
/* reprise apres erreur                                               */

typedef struct {
    Essai essai;
    int racines, portees, modules, cadres;
    Appel *appels;
    Source *source;
} Reprise;

static void reprise_ouvrir(Reprise *r) {
    r->racines = g_nb_racines;
    r->portees = environnement_profondeur();
    r->modules = g_nb_modules_en_cours;
    r->appels = g_appels;
    r->source = g_source;
    r->cadres = g_nb_cadres;
    r->essai.message = NULL;
    r->essai.precedent = g_essai;
    g_essai = &r->essai;
}

static void reprise_fermer(Reprise *r) { g_essai = r->essai.precedent; }

static void reprise_retablir(Reprise *r) {
    g_nb_racines = r->racines;
    environnement_retablir(r->portees);
    g_nb_cadres = r->cadres;
    while (g_nb_modules_en_cours > r->modules) {
        free(g_modules_en_cours[--g_nb_modules_en_cours]);
        char *dossier = g_dossiers_precedents[g_nb_modules_en_cours];
        snprintf(g_dossier_actuel, sizeof(g_dossier_actuel), "%s", dossier);
        free(dossier);
    }
    g_appels = r->appels;
    g_source = r->source;
    reprise_fermer(r);
}

/* A part, pour que setjmp ne prive pas executer_instruction de ses optimisations. */
static __attribute__((noinline)) Resultat executer_essaie(Noeud *n, Environnement *env) {
    Reprise reprise;
    reprise_ouvrir(&reprise);
    if (setjmp(reprise.essai.saut) == 0) {
        Environnement *sous_env = environnement_creer(env);
        Resultat r = executer_bloc(n->bloc, n->nb_bloc, sous_env);
        environnement_detruire(sous_env);
        reprise_fermer(&reprise);
        return r;
    }
    reprise_retablir(&reprise);
    Environnement *sous_env = environnement_creer(env);
    if (n->nom) environnement_ajouter(sous_env, n->nom, valeur_texte(reprise.essai.message));
    free(reprise.essai.message);
    Resultat r = executer_bloc(n->sinon, n->nb_sinon, sous_env);
    environnement_detruire(sous_env);
    return r;
}

/* Bloc d'un essaie compile, a partir de l'instruction debut. Renvoie 0 et le
   message si une erreur l'a interrompu. */
int essayer(Code *code, Environnement *env, int base, int debut, Resultat *r, Valeur *message) {
    Reprise reprise;
    reprise_ouvrir(&reprise);
    if (setjmp(reprise.essai.saut) == 0) {
        *r = machine_reprendre(code, env, base, debut);
        reprise_fermer(&reprise);
        return 1;
    }
    reprise_retablir(&reprise);
    *message = valeur_texte(reprise.essai.message);
    free(reprise.essai.message);
    return 0;
}

/* Valeur d'une borne ou d'un pas de boucle. */
static Valeur evaluer_nombre(Noeud *n, Environnement *env) {
    Valeur v = evaluer(n, env);
    if (!valeur_est_nombre(v)) erreur_levee_f(n->ligne, "une boucle 'pour' attend des nombres, pas %s", valeur_nom_type(v));
    return v;
}

/* Un bloc qui ne declare rien n'a pas besoin de sa propre portee. */
static int bloc_declare(Noeud **instructions, int n) {
    for (int i = 0; i < n; i++) {
        switch (instructions[i]->type) {
            case N_DECLARATION: case N_DEMANDE: case N_FONCTION_DEF: case N_IMPORTATION: case N_CLASSE: return 1;
            default: break;
        }
    }
    return 0;
}

static Resultat executer_sous_bloc(Noeud **instructions, int n, Environnement *env) {
    if (!bloc_declare(instructions, n)) return executer_bloc(instructions, n, env);
    Environnement *sous_env = environnement_creer(env);
    Resultat r = executer_bloc(instructions, n, sous_env);
    environnement_detruire(sous_env);
    return r;
}

/* La meme portee sert a tous les tours, sauf si une fonction creee dans la
   boucle l'a gardee. */
static Resultat executer_tour(Noeud *n, Environnement *env, Environnement **portee, Valeur v) {
    if ((*portee)->capture) {
        environnement_detruire(*portee);
        *portee = environnement_creer(env);
    }
    (*portee)->compte = 0;
    environnement_ajouter(*portee, n->nom, v);
    return executer_bloc(n->bloc, n->nb_bloc, *portee);
}

static Resultat parcourir_nombres(Noeud *n, Environnement *env, Environnement *portee, Valeur depart, Valeur fin, Valeur pas) {
    if (depart.type == V_ENTIER && fin.type == V_ENTIER && pas.type == V_ENTIER) {
        long long i = depart.comme.entier, dernier = fin.comme.entier, p = pas.comme.entier;
        while (p > 0 ? i <= dernier : i >= dernier) {
            Resultat r = executer_tour(n, env, &portee, valeur_entier(i));
            if (r.statut == STATUT_ARRETE) break;
            if (r.statut == STATUT_RETOURNE) return r;
            if (__builtin_add_overflow(i, p, &i)) break;
        }
        return resultat_normal();
    }

    /* Multiplier plutot qu'additionner : l'erreur d'arrondi ne s'accumule
       pas. La tolerance garde la derniere valeur (0.3 de 0 a 0.3 pas 0.1). */
    double d = valeur_comme_reel(depart), f = valeur_comme_reel(fin), p = valeur_comme_reel(pas);
    double tolerance = fabs(p) * 1e-9;
    for (double k = 0;; k++) {
        double x = d + k * p;
        if (!(p > 0 ? x <= f + tolerance : x >= f - tolerance)) break;
        Resultat r = executer_tour(n, env, &portee, valeur_reel(x));
        if (r.statut == STATUT_ARRETE) break;
        if (r.statut == STATUT_RETOURNE) return r;
    }
    return resultat_normal();
}

static Resultat executer_pour(Noeud *n, Environnement *env) {
    Valeur depart = evaluer_nombre(n->depart, env);
    Valeur fin = evaluer_nombre(n->fin, env);
    Valeur pas = n->pas ? evaluer_nombre(n->pas, env) : valeur_entier(1);
    if (valeur_comme_reel(pas) == 0.0) erreur_execution(n->ligne, "le pas d'une boucle 'pour' ne peut pas etre zero");
    int profondeur = environnement_profondeur();
    Resultat r = parcourir_nombres(n, env, environnement_creer(env), depart, fin, pas);
    environnement_retablir(profondeur);
    return r;
}

static Resultat executer_pour_chaque(Noeud *n, Environnement *env) {
    Valeur iterable = evaluer(n->expression, env);
    int base = g_nb_racines;
    if (iterable.type == V_DICO) iterable = appeler_native("cles", &iterable, 1, n->ligne);
    if (iterable.type != V_LISTE && iterable.type != V_TEXTE) {
        erreur_levee_f(n->ligne, "'pour chaque' attend une liste, un dictionnaire ou un texte, pas %s", valeur_nom_type(iterable));
    }
    racine_pousser(iterable);
    Resultat r = resultat_normal();
    int profondeur = environnement_profondeur();
    Environnement *portee = environnement_creer(env);
    if (iterable.type == V_LISTE) {
        /* la liste peut changer de taille pendant le parcours */
        for (int i = 0; i < iterable.comme.liste->compte; i++) {
            r = executer_tour(n, env, &portee, iterable.comme.liste->elements[i]);
            if (r.statut == STATUT_ARRETE || r.statut == STATUT_RETOURNE) break;
        }
    } else {
        size_t taille = texte_entete(iterable.comme.texte)->octets;
        for (size_t i = 0; i < taille;) {
            int32_t code;
            size_t k = (size_t)utf8_lire(iterable.comme.texte + i, taille - i, &code);
            r = executer_tour(n, env, &portee, valeur_texte_n(iterable.comme.texte + i, k));
            if (r.statut == STATUT_ARRETE || r.statut == STATUT_RETOURNE) break;
            i += k;
        }
    }
    environnement_retablir(profondeur);
    g_nb_racines = base;
    return r.statut == STATUT_RETOURNE ? r : resultat_normal();
}

void ecrire_index(Valeur conteneur, Valeur index, Valeur valeur, int ligne) {
    if (conteneur.type == V_LISTE) {
        Liste *l = conteneur.comme.liste;
        l->elements[indice_reel(index, (size_t)l->compte, ligne)] = valeur;
    } else if (conteneur.type == V_DICO) {
        exiger_cle(index, ligne);
        dico_definir(conteneur.comme.dico, index, valeur);
    } else if (conteneur.type == V_TEXTE) {
        erreur_execution(ligne, "un texte ne se modifie pas caractere par caractere (voir texte.remplacer)");
    } else {
        erreur_levee_f(ligne, "impossible d'indexer cette valeur (%s)", valeur_nom_type(conteneur));
    }
}

static void affecter_index(Noeud *n, Environnement *env) {
    int base = g_nb_racines;
    Valeur conteneur = evaluer(n->cible, env);
    racine_pousser(conteneur);
    Valeur index = evaluer(n->index, env);
    racine_pousser(index);
    Valeur ancienne = valeur_rien();
    if (n->composee) {
        ancienne = lire_index(conteneur, index, n->ligne);
        racine_pousser(ancienne);
    }
    Valeur valeur = evaluer(n->expression, env);
    if (n->composee) valeur = appliquer(n->operateur, ancienne, valeur, n->ligne);
    g_nb_racines = base;
    ecrire_index(conteneur, index, valeur, n->ligne);
}

/* Garde en texte ce qui perdrait de l'information en devenant un nombre :
   numero de telephone, code postal, "+237...". */
static Valeur interpreter_saisie(const char *s) {
    Valeur v;
    const char *p = *s == '-' ? s + 1 : s;
    int zero_initial = p[0] == '0' && isdigit((unsigned char)p[1]);
    if (*s != '+' && !zero_initial && lire_nombre_texte(s, &v)) return v;
    return valeur_texte(s);
}

void afficher_valeur(Valeur v) {
    if (v.type == V_TEXTE) {
        fwrite(v.comme.texte, 1, texte_entete(v.comme.texte)->octets, stdout);
        return;
    }
    if (v.type == V_ENTIER) {
        char court[24];
        fwrite(court, 1, (size_t)entier_ecrire(v.comme.entier, court), stdout);
        return;
    }
    char *s = valeur_formater(v);
    fputs(s, stdout);
    free(s);
}

Valeur cles_de(Valeur dico, int ligne) { return appeler_native("cles", &dico, 1, ligne); }

static Resultat executer_instruction(Noeud *n, Environnement *env) {
    memoire_point_sur();
    g_ligne = n->ligne;
    if (hook_avant_instruction) hook_avant_instruction(n, env);
    else if (n->type == N_TANTQUE || n->type == N_POUR || n->type == N_POUR_CHAQUE) {
        Code *code = machine_code_boucle(n);
        if (code) return machine_executer(code, env, g_nb_racines, 0, n->ligne);
    }
    switch (n->type) {
        case N_DECLARATION:
            environnement_definir(env, n->nom, evaluer(n->expression, env));
            return resultat_normal();

        case N_AFFECTATION: {
            Valeur v = evaluer(n->expression, env);
            Valeur *cible = environnement_chercher_cache(env, n->nom, &n->cache_niveau, &n->cache_indice);
            if (!cible) nom_inconnu("impossible d'assigner, variable non declaree (ecrire 'soit' la premiere fois)", n->nom, env, n->ligne);
            *cible = v;
            return resultat_normal();
        }

        case N_AFFECTATION_INDEX:
            affecter_index(n, env);
            return resultat_normal();

        case N_AFFICHE: {
            for (int i = 0; i < n->nb_enfants; i++) {
                Valeur v = evaluer(n->enfants[i], env);
                if (i > 0) putchar(' ');
                afficher_valeur(v);
            }
            putchar('\n');
            return resultat_normal();
        }

        case N_DEMANDE: {
            if (n->constante.type == V_TEXTE) fputs(n->constante.comme.texte, stdout);
            fflush(stdout);
            char *saisie = lire_ligne_entree();
            Valeur v = interpreter_saisie(saisie ? saisie : "");
            free(saisie);
            environnement_definir(env, n->nom, v);
            return resultat_normal();
        }

        case N_ESSAIE: return executer_essaie(n, env);

        case N_SI: {
            for (int i = 0; i < n->nb_branches; i++) {
                if (valeur_est_vraie(evaluer(n->branches[i].condition, env))) {
                    return executer_sous_bloc(n->branches[i].bloc, n->branches[i].nb_bloc, env);
                }
            }
            if (n->sinon) return executer_sous_bloc(n->sinon, n->nb_sinon, env);
            return resultat_normal();
        }

        case N_TANTQUE: {
            while (valeur_est_vraie(evaluer(n->expression, env))) {
                Resultat r = executer_sous_bloc(n->bloc, n->nb_bloc, env);
                if (r.statut == STATUT_ARRETE) break;
                if (r.statut == STATUT_RETOURNE) return r;
            }
            return resultat_normal();
        }

        case N_POUR: return executer_pour(n, env);
        case N_POUR_CHAQUE: return executer_pour_chaque(n, env);

        case N_FONCTION_DEF:
            environnement_definir(env, n->nom, creer_fonction(n, env));
            return resultat_normal();

        case N_CLASSE:
            definir_classe(n, env);
            return resultat_normal();

        case N_AFFECTATION_MEMBRE:
            affecter_membre(n, env);
            return resultat_normal();

        case N_RETOURNE: {
            Resultat r;
            r.statut = STATUT_RETOURNE;
            r.valeur = n->expression ? evaluer(n->expression, env) : valeur_rien();
            return r;
        }

        case N_ARRETE: { Resultat r; r.statut = STATUT_ARRETE; r.valeur = valeur_rien(); return r; }
        case N_CONTINUE: { Resultat r; r.statut = STATUT_CONTINUE; r.valeur = valeur_rien(); return r; }

        case N_EXPR_INSTRUCTION:
            evaluer(n->expression, env);
            return resultat_normal();

        case N_IMPORTATION:
            executer_importation(n, env);
            return resultat_normal();

        default:
            erreur_execution(n->ligne, "instruction inconnue");
            return resultat_normal();
    }
}

static Resultat executer_bloc(Noeud **instructions, int n, Environnement *env) {
    for (int i = 0; i < n; i++) {
        Resultat r = executer_instruction(instructions[i], env);
        if (r.statut != STATUT_NORMAL) return r;
    }
    return resultat_normal();
}

void interpreteur_executer(Noeud *programme, Environnement *globales) {
    executer_bloc(programme->instructions, programme->nb_instructions, globales);
}

int interpreteur_executer_interactif(const char *texte, Environnement *globales) {
    Reprise reprise;
    Source *precedente = g_source;
    g_source = source_creer("console", texte, 0);
    reprise_ouvrir(&reprise);
    if (setjmp(reprise.essai.saut) == 0) {
        Noeud *programme = analyseur_analyser(lexer_tokeniser(texte));
        for (int i = 0; i < programme->nb_instructions; i++) {
            Noeud *n = programme->instructions[i];
            if (n->type != N_EXPR_INSTRUCTION) { executer_instruction(n, globales); continue; }
            memoire_point_sur();
            g_ligne = n->ligne;
            Valeur v = evaluer(n->expression, globales);
            if (v.type == V_RIEN) continue;
            char *s = valeur_formater(v);
            printf("%s\n", s);
            free(s);
        }
        reprise_fermer(&reprise);
        g_source = precedente;
        return 1;
    }
    reprise_retablir(&reprise);
    erreur_afficher(reprise.essai.ligne, reprise.essai.message);
    free(reprise.essai.message);
    g_source = precedente;
    return 0;
}

Environnement *interpreteur_initialiser(void) {
    pile_initialiser();
    memoire_initialiser();
    return environnement_creer_permanent();
}

void interpreteur_erreur(int ligne, const char *msg) {
    erreur_lever(ligne, msg);
}

Valeur interpreteur_appeler(Valeur fonction, Valeur *args, int nb_args, int ligne) {
    if (fonction.type != V_FONCTION) {
        erreur_lever(ligne, "callback attendu : la valeur fournie n'est pas une fonction");
    }
    /* Appele depuis la boucle de messages de Windows : une erreur ne doit pas
       sauter par-dessus elle jusqu'a un 'essaie' exterieur. */
    Essai *essai = g_essai;
    g_essai = NULL;
    Valeur r = appeler_fonction(fonction.comme.fonction, args, nb_args, ligne);
    g_essai = essai;
    return r;
}
