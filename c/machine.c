/* Machine a registres. Les variables d'un bloc deviennent des cases de
   g_racines, trouvees a la compilation au lieu d'etre cherchees par leur nom.
   Un bloc qui cree une fonction ou une classe garde ses variables apres son
   execution : il reste a interpreteur.c, comme demande et importe. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "erreur.h"
#include "interne.h"
#include "memoire.h"
#include "symbole.h"
#include "utf8.h"

#define REGISTRES_MAX 60000
#define CADRES_MAX 262144

/* R : registre, K : constante, c : registre ou constante (negatif) */
#define OPS(X) \
    X(COPIER) X(CONSTANTE) X(LIRE_NOM) X(ECRIRE_NOM) X(OPPOSE) X(NON) \
    X(PLUS) X(MOINS) X(FOIS) X(DIVISE) X(MODULO) X(EGAL) X(DIFFERENT) X(INF) X(SUP) X(INF_EGAL) X(SUP_EGAL) \
    X(SAUT) X(SAUT_ARRIERE) X(SI_FAUX) X(SI_VRAI) \
    X(SAUF_EGAL) X(SAUF_DIFFERENT) X(SAUF_INF) X(SAUF_SUP) X(SAUF_INF_EGAL) X(SAUF_SUP_EGAL) \
    X(LISTE) X(LISTE_AJOUTER) X(DICO) X(DICO_CLE) X(DICO_DEFINIR) X(TEXTE_VIDE) X(TEXTE_JOINDRE) \
    X(LIRE_INDEX) X(ECRIRE_INDEX) X(OPERER) X(LIRE_MEMBRE) X(ECRIRE_MEMBRE) X(EXIGER_OBJET) \
    X(AJOUTER_NOM) X(JOINDRE) X(JOINDRE_NOM) X(SAUF_TEXTE) X(SAUF_TEXTE_NOM) \
    X(ESSAYER) X(QUITTER) X(APPEL_COEUR) X(APPEL_NOM) X(APPEL_REGISTRE) X(PREPARER_MEMBRE) X(APPEL_MEMBRE) \
    X(NOMBRE) X(POUR_DEBUT) X(POUR_SUITE) X(CHAQUE_DEBUT) X(CHAQUE_SUITE) \
    X(AFFICHER) X(LIGNE_FINIE) X(RETOUR) X(FIN)
enum {
#define X(nom) I_##nom,
    OPS(X)
#undef X
};

/* Variable visible a un endroit du code. La chaine n'est jamais modifiee :
   chaque declaration ajoute un maillon devant les autres. */
typedef struct Locale { const char *nom; int registre; struct Locale *suivante; } Locale;

/* prend : le registre b ne sert plus ensuite, son texte peut etre agrandi. */
typedef struct { short op, prend; int a, b, c; Noeud *n; Locale *visibles; } Instr;

struct Code {
    Instr *instrs;
    int nb, capacite;
    Valeur *constantes;
    int nb_constantes, cap_constantes;
    int nb_registres;
};

/* ------------------------------------------------------------------ */
/* compilation                                                        */

typedef struct Boucle { struct Boucle *externe; int *arrets, nb_arrets; int *suites, nb_suites; int essais; } Boucle;

typedef struct {
    Code *code;
    Locale *locales, *debut_bloc; /* debut_bloc : premiere locale hors du bloc en cours */
    int libre;
    int refuse;
    Boucle *boucle;
    int essais; /* nombre d'essaie autour de l'instruction */
} Compilateur;

static int emettre(Compilateur *k, int op, int a, int b, int c, Noeud *n) {
    Code *code = k->code;
    if (code->nb >= code->capacite) {
        code->capacite = code->capacite ? code->capacite * 2 : 32;
        code->instrs = memoire_reallouer(code->instrs, sizeof(Instr) * (size_t)code->capacite);
    }
    code->instrs[code->nb] = (Instr){(short)op, 0, a, b, c, n, k->locales};
    return code->nb++;
}

static int reserver(Compilateur *k, int nb) {
    int r = k->libre;
    k->libre += nb;
    if (k->libre > REGISTRES_MAX) { k->refuse = 1; k->libre = r; }
    if (k->libre > k->code->nb_registres) k->code->nb_registres = k->libre;
    return r;
}

static int constante(Compilateur *k, Valeur v) {
    Code *c = k->code;
    if (c->nb_constantes >= c->cap_constantes) {
        c->cap_constantes = c->cap_constantes ? c->cap_constantes * 2 : 8;
        c->constantes = memoire_reallouer(c->constantes, sizeof(Valeur) * (size_t)c->cap_constantes);
    }
    c->constantes[c->nb_constantes] = v; /* les textes litteraux sont permanents */
    return c->nb_constantes++;
}

static Locale *locale(Locale *l, const char *nom) {
    for (; l; l = l->suivante) if (l->nom == nom) return l;
    return NULL;
}

static int declarer(Compilateur *k, const char *nom, int registre) {
    Locale *l = memoire_allouer(sizeof(Locale));
    *l = (Locale){nom, registre, k->locales};
    k->locales = l;
    return registre;
}

static int litteral(Noeud *n, Valeur *v) {
    switch (n->type) {
        case N_LITTERAL_ENTIER: *v = valeur_entier(n->entier); return 1;
        case N_LITTERAL_REEL: *v = valeur_reel(n->reel); return 1;
        case N_LITTERAL_TEXTE: *v = n->constante; return 1;
        case N_LITTERAL_BOOLEEN: *v = valeur_booleen(n->booleen); return 1;
        case N_LITTERAL_RIEN: *v = valeur_rien(); return 1;
        default: return 0;
    }
}

static void expression(Compilateur *k, Noeud *n, int dest);

/* Registre contenant la valeur, sans copie si c'est une variable du bloc. */
static int operande(Compilateur *k, Noeud *n) {
    if (n->type == N_VARIABLE) {
        Locale *l = locale(k->locales, n->nom);
        if (l) return l->registre;
    }
    int r = reserver(k, 1);
    expression(k, n, r);
    return r;
}

static int operande_ou_constante(Compilateur *k, Noeud *n) {
    Valeur v;
    return litteral(n, &v) ? -1 - constante(k, v) : operande(k, n);
}

static int arguments(Compilateur *k, Noeud *n) {
    int debut = k->libre;
    for (int i = 0; i < n->nb_enfants; i++) expression(k, n->enfants[i], reserver(k, 1));
    return debut;
}

static void expression(Compilateur *k, Noeud *n, int dest) {
    pile_verifier(n->ligne);
    int marque = k->libre;
    Valeur v;
    if (litteral(n, &v)) { emettre(k, I_CONSTANTE, dest, constante(k, v), 0, n); return; }
    switch (n->type) {
        case N_VARIABLE: {
            Locale *l = locale(k->locales, n->nom);
            if (!l) emettre(k, I_LIRE_NOM, dest, 0, 0, n);
            else if (l->registre != dest) emettre(k, I_COPIER, dest, l->registre, 0, n);
            break;
        }
        case N_UNAIRE:
            emettre(k, n->operateur == OP_NON ? I_NON : I_OPPOSE, dest, operande(k, n->expression), 0, n);
            break;
        case N_BINAIRE: {
            if (n->operateur == OP_ET || n->operateur == OP_OU) {
                int r = reserver(k, 1);
                expression(k, n->gauche, r);
                int saut = emettre(k, n->operateur == OP_ET ? I_SI_FAUX : I_SI_VRAI, 0, r, 0, n);
                expression(k, n->droite, r);
                k->code->instrs[saut].a = k->code->nb;
                emettre(k, I_COPIER, dest, r, 0, n);
                break;
            }
            int g = operande(k, n->gauche);
            int d = operande_ou_constante(k, n->droite);
            int i = emettre(k, I_PLUS + (int)n->operateur, dest, g, d, n);
            k->code->instrs[i].prend = n->operateur == OP_PLUS && (g >= marque || g == dest);
            break;
        }
        case N_LISTE: {
            int r = reserver(k, 1);
            emettre(k, I_LISTE, r, 0, 0, n);
            for (int i = 0; i < n->nb_enfants; i++) {
                int m = k->libre;
                emettre(k, I_LISTE_AJOUTER, r, operande(k, n->enfants[i]), 0, n);
                k->libre = m;
            }
            emettre(k, I_COPIER, dest, r, 0, n);
            break;
        }
        case N_DICO: {
            int r = reserver(k, 1);
            emettre(k, I_DICO, r, 0, 0, n);
            for (int i = 0; i < n->nb_enfants; i += 2) {
                int m = k->libre;
                int cle = operande(k, n->enfants[i]);
                emettre(k, I_DICO_CLE, cle, 0, 0, n->enfants[i]);
                emettre(k, I_DICO_DEFINIR, r, cle, operande(k, n->enfants[i + 1]), n);
                k->libre = m;
            }
            emettre(k, I_COPIER, dest, r, 0, n);
            break;
        }
        case N_TEXTE_F: {
            int r = reserver(k, 1);
            emettre(k, I_TEXTE_VIDE, r, 0, 0, n);
            for (int i = 0; i < n->nb_enfants; i++) {
                int m = k->libre;
                emettre(k, I_TEXTE_JOINDRE, r, operande(k, n->enfants[i]), 0, n);
                k->libre = m;
            }
            emettre(k, I_COPIER, dest, r, 0, n);
            break;
        }
        case N_INDEXATION: {
            int g = operande(k, n->cible);
            int i = operande_ou_constante(k, n->index);
            emettre(k, I_LIRE_INDEX, dest, g, i, n);
            break;
        }
        case N_ACCES_MEMBRE:
            emettre(k, I_LIRE_MEMBRE, dest, operande(k, n->cible), 0, n);
            break;
        case N_APPEL: {
            int base = reserver(k, 1);
            arguments(k, n);
            int coeur = appel_coeur(n);
            if (coeur >= 0) { emettre(k, I_APPEL_COEUR, dest, base, coeur, n); break; }
            Locale *l = appel_cherche_nom(n) ? locale(k->locales, n->nom) : NULL;
            emettre(k, l ? I_APPEL_REGISTRE : I_APPEL_NOM, dest, base, l ? l->registre : 0, n);
            break;
        }
        case N_APPEL_METHODE: {
            int base = reserver(k, 3);
            expression(k, n->cible, base);
            emettre(k, I_PREPARER_MEMBRE, base, 0, 0, n);
            arguments(k, n);
            emettre(k, I_APPEL_MEMBRE, dest, base, 0, n);
            break;
        }
        default: k->refuse = 1;
    }
    k->libre = marque;
}

/* Saute si la condition est fausse ; renvoie l'instruction a completer. */
static int condition(Compilateur *k, Noeud *n) {
    int marque = k->libre, saut;
    if (n->type == N_BINAIRE && n->operateur >= OP_EGAL && n->operateur <= OP_SUP_EGAL) {
        int g = operande(k, n->gauche);
        int d = operande_ou_constante(k, n->droite);
        saut = emettre(k, I_SAUF_EGAL + (int)(n->operateur - OP_EGAL), 0, g, d, n);
    } else {
        saut = emettre(k, I_SI_FAUX, 0, operande(k, n), 0, n);
    }
    k->libre = marque;
    return saut;
}

static void instruction(Compilateur *k, Noeud *n);

static void bloc(Compilateur *k, Noeud **instructions, int n) {
    Locale *locales = k->locales, *debut = k->debut_bloc;
    int libre = k->libre;
    k->debut_bloc = locales;
    for (int i = 0; i < n && !k->refuse; i++) instruction(k, instructions[i]);
    k->locales = locales;
    k->debut_bloc = debut;
    k->libre = libre;
}

static void noter(int **tab, int *nb, int v) {
    *tab = memoire_reallouer(*tab, sizeof(int) * (size_t)(*nb + 1));
    (*tab)[(*nb)++] = v;
}

static void viser(Compilateur *k, int *sauts, int nb, int cible) {
    for (int i = 0; i < nb; i++) k->code->instrs[sauts[i]].a = cible;
    free(sauts);
}

static void boucle_corps(Compilateur *k, Boucle *b, Noeud *n) {
    *b = (Boucle){k->boucle, NULL, 0, NULL, 0, k->essais};
    k->boucle = b;
    bloc(k, n->bloc, n->nb_bloc);
    k->boucle = b->externe;
}

/* 1 si evaluer n ne peut changer aucune variable. */
static int sans_effet(Noeud *n) {
    Valeur v;
    if (litteral(n, &v)) return 1;
    switch (n->type) {
        case N_VARIABLE: return 1;
        case N_UNAIRE: return sans_effet(n->expression);
        case N_BINAIRE: return sans_effet(n->gauche) && sans_effet(n->droite);
        case N_INDEXATION: return sans_effet(n->cible) && sans_effet(n->index);
        case N_ACCES_MEMBRE: return sans_effet(n->cible);
        case N_APPEL: if (appel_coeur(n) < 0) return 0; break;
        case N_TEXTE_F: break;
        default: return 0;
    }
    for (int i = 0; i < n->nb_enfants; i++) if (!sans_effet(n->enfants[i])) return 0;
    return 1;
}

/* s = s + a + b... : si s est un texte, tout est ajoute a sa fin. */
static int affectation_ajout(Compilateur *k, Noeud *n, Locale *l) {
    Noeud *morceaux[16], *e = n->expression;
    int nb = 0;
    while (e->type == N_BINAIRE && e->operateur == OP_PLUS && nb < 16 && sans_effet(e->droite)) {
        morceaux[nb++] = e->droite;
        e = e->gauche;
    }
    if (!nb || e->type != N_VARIABLE || e->nom != n->nom) return 0;
    if (nb == 1) {
        if (l) return 0; /* expression() le fait deja sur place */
        emettre(k, I_AJOUTER_NOM, operande_ou_constante(k, morceaux[0]), 0, 0, e);
        return 1;
    }
    int sinon = emettre(k, l ? I_SAUF_TEXTE : I_SAUF_TEXTE_NOM, 0, l ? l->registre : 0, 0, e);
    int debut = k->libre;
    for (int i = nb - 1; i >= 0; i--) expression(k, morceaux[i], reserver(k, 1));
    for (int i = 0; i < nb; i++) {
        if (l) emettre(k, I_JOINDRE, l->registre, debut + i, 0, n);
        else emettre(k, I_JOINDRE_NOM, debut + i, 0, 0, e);
    }
    int fin = emettre(k, I_SAUT, 0, 0, 0, n);
    k->code->instrs[sinon].a = k->code->nb;
    if (l) {
        expression(k, n->expression, l->registre);
    } else {
        int t = reserver(k, 1);
        expression(k, n->expression, t);
        emettre(k, I_ECRIRE_NOM, t, 0, 0, n);
    }
    k->code->instrs[fin].a = k->code->nb;
    return 1;
}

static void instruction(Compilateur *k, Noeud *n) {
    pile_verifier(n->ligne);
    int marque = k->libre;
    Boucle b;
    switch (n->type) {
        case N_DECLARATION: {
            /* deja declaree dans ce bloc : la meme variable change de valeur */
            Locale *l = k->locales;
            while (l != k->debut_bloc && l->nom != n->nom) l = l->suivante;
            int r = l != k->debut_bloc ? l->registre : reserver(k, 1);
            expression(k, n->expression, r);
            if (l == k->debut_bloc) declarer(k, n->nom, r);
            return;
        }
        case N_AFFECTATION: {
            Locale *l = locale(k->locales, n->nom);
            if (affectation_ajout(k, n, l)) break;
            if (l) { expression(k, n->expression, l->registre); break; }
            emettre(k, I_ECRIRE_NOM, operande(k, n->expression), 0, 0, n);
            break;
        }
        case N_AFFECTATION_INDEX: {
            int c = operande(k, n->cible), i = operande(k, n->index);
            if (n->composee) {
                int r = reserver(k, 1);
                emettre(k, I_LIRE_INDEX, r, c, i, n);
                emettre(k, I_OPERER, r, r, operande(k, n->expression), n);
                emettre(k, I_ECRIRE_INDEX, c, i, r, n);
            } else {
                emettre(k, I_ECRIRE_INDEX, c, i, operande(k, n->expression), n);
            }
            break;
        }
        case N_AFFECTATION_MEMBRE: {
            int c = operande(k, n->cible);
            emettre(k, I_EXIGER_OBJET, c, 0, 0, n);
            int r;
            if (n->composee) {
                r = reserver(k, 1);
                emettre(k, I_LIRE_MEMBRE, r, c, 0, n);
                emettre(k, I_OPERER, r, r, operande(k, n->expression), n);
            } else {
                r = operande(k, n->expression);
            }
            emettre(k, I_ECRIRE_MEMBRE, c, r, 0, n);
            break;
        }
        case N_AFFICHE:
            for (int i = 0; i < n->nb_enfants; i++) {
                int m = k->libre;
                emettre(k, I_AFFICHER, operande(k, n->enfants[i]), i, 0, n);
                k->libre = m;
            }
            emettre(k, I_LIGNE_FINIE, 0, 0, 0, n);
            break;
        case N_SI: {
            int *fins = NULL, nb = 0;
            for (int i = 0; i < n->nb_branches; i++) {
                int faux = condition(k, n->branches[i].condition);
                bloc(k, n->branches[i].bloc, n->branches[i].nb_bloc);
                if (i + 1 < n->nb_branches || n->sinon) noter(&fins, &nb, emettre(k, I_SAUT, 0, 0, 0, n));
                k->code->instrs[faux].a = k->code->nb;
            }
            if (n->sinon) bloc(k, n->sinon, n->nb_sinon);
            viser(k, fins, nb, k->code->nb);
            break;
        }
        case N_TANTQUE: {
            int debut = k->code->nb;
            int faux = condition(k, n->expression);
            boucle_corps(k, &b, n);
            viser(k, b.suites, b.nb_suites, k->code->nb);
            emettre(k, I_SAUT_ARRIERE, debut, 0, 0, n);
            k->code->instrs[faux].a = k->code->nb;
            viser(k, b.arrets, b.nb_arrets, k->code->nb);
            break;
        }
        case N_POUR: case N_POUR_CHAQUE: {
            /* pour : valeur, fin, pas, tour ; pour chaque : liste, position */
            int r = reserver(k, 5), debut, suite;
            Locale *locales = k->locales;
            if (n->type == N_POUR) {
                expression(k, n->depart, r);
                emettre(k, I_NOMBRE, r, 0, 0, n->depart);
                expression(k, n->fin, r + 1);
                emettre(k, I_NOMBRE, r + 1, 0, 0, n->fin);
                if (n->pas) {
                    expression(k, n->pas, r + 2);
                    emettre(k, I_NOMBRE, r + 2, 0, 0, n->pas);
                } else {
                    emettre(k, I_CONSTANTE, r + 2, constante(k, valeur_entier(1)), 0, n);
                }
                debut = emettre(k, I_POUR_DEBUT, 0, r, 0, n);
                suite = I_POUR_SUITE;
            } else {
                expression(k, n->expression, r);
                debut = emettre(k, I_CHAQUE_DEBUT, 0, r, 0, n);
                suite = I_CHAQUE_SUITE;
            }
            /* la variable et le bloc partagent la meme portee */
            Locale *externe = k->debut_bloc;
            declarer(k, n->nom, r + 4);
            b = (Boucle){k->boucle, NULL, 0, NULL, 0, k->essais};
            k->boucle = &b;
            k->debut_bloc = locales;
            int libre = k->libre;
            for (int i = 0; i < n->nb_bloc && !k->refuse; i++) instruction(k, n->bloc[i]);
            k->libre = libre;
            k->debut_bloc = externe;
            k->boucle = b.externe;
            k->locales = locales;
            viser(k, b.suites, b.nb_suites, k->code->nb);
            emettre(k, suite, debut + 1, r, 0, n);
            k->code->instrs[debut].a = k->code->nb;
            viser(k, b.arrets, b.nb_arrets, k->code->nb);
            break;
        }
        case N_ARRETE: case N_CONTINUE: {
            if (!k->boucle) { k->refuse = 1; break; }
            int sorties = k->essais - k->boucle->essais;
            int saut = emettre(k, sorties ? I_QUITTER : I_SAUT, 0, sorties, 0, n);
            if (n->type == N_ARRETE) noter(&k->boucle->arrets, &k->boucle->nb_arrets, saut);
            else noter(&k->boucle->suites, &k->boucle->nb_suites, saut);
            break;
        }
        case N_ESSAIE: {
            int erreur = reserver(k, 1);
            int essai = emettre(k, I_ESSAYER, 0, erreur, 0, n);
            k->essais++;
            bloc(k, n->bloc, n->nb_bloc);
            int fin = emettre(k, I_QUITTER, 0, 1, 0, n);
            k->essais--;
            k->code->instrs[essai].a = k->code->nb;
            Locale *locales = k->locales, *externe = k->debut_bloc;
            k->debut_bloc = locales;
            if (n->nom) declarer(k, n->nom, erreur);
            for (int i = 0; i < n->nb_sinon && !k->refuse; i++) instruction(k, n->sinon[i]);
            k->locales = locales;
            k->debut_bloc = externe;
            k->code->instrs[fin].a = k->code->nb;
            break;
        }
        case N_RETOURNE:
            if (n->expression) emettre(k, I_RETOUR, operande(k, n->expression), 0, 0, n);
            else emettre(k, I_RETOUR, -1 - constante(k, valeur_rien()), 0, 0, n);
            break;
        case N_EXPR_INSTRUCTION:
            expression(k, n->expression, reserver(k, 1));
            break;
        default: k->refuse = 1;
    }
    k->libre = marque;
}

static Code *terminer(Compilateur *k, Noeud *n) {
    emettre(k, I_FIN, 0, 0, 0, n);
    if (!k->refuse) return k->code;
    free(k->code->instrs);
    free(k->code->constantes);
    free(k->code);
    return NULL;
}

Code *machine_code_fonction(Noeud *f) {
    if (f->code_essaye) return f->code;
    f->code_essaye = 1;
    f->enveloppe = fonction_enveloppe(f);
    Compilateur k = {memoire_allouer(sizeof(Code)), NULL, NULL, 0, 0, NULL, 0};
    memset(k.code, 0, sizeof(Code));
    for (int i = 0; i < f->nb_parametres; i++) declarer(&k, f->parametres[i], reserver(&k, 1));
    for (int i = 0; i < f->nb_bloc && !k.refuse; i++) instruction(&k, f->bloc[i]);
    return f->code = terminer(&k, f);
}

Code *machine_code_boucle(Noeud *n) {
    if (n->code_essaye) return n->code;
    n->code_essaye = 1;
    Compilateur k = {memoire_allouer(sizeof(Code)), NULL, NULL, 0, 0, NULL, 0};
    memset(k.code, 0, sizeof(Code));
    instruction(&k, n);
    return n->code = terminer(&k, n);
}

/* ------------------------------------------------------------------ */
/* execution                                                          */

static _Noreturn void inconnu(const char *quoi, const Instr *i, const Valeur *r, Environnement *env) {
    /* reconstruit la portee pour que les suggestions voient les variables du bloc */
    Environnement *e = environnement_creer(env);
    for (Locale *l = i->visibles; l; l = l->suivante) environnement_definir(e, l->nom, r[l->registre]);
    nom_inconnu(quoi, i->n->nom, e, i->n->ligne);
}

static int pour_position(Valeur *r, double k) {
    double d = valeur_comme_reel(r[0]), f = valeur_comme_reel(r[1]), p = valeur_comme_reel(r[2]);
    double x = d + k * p, tolerance = fabs(p) * 1e-9;
    if (!(p > 0 ? x <= f + tolerance : x >= f - tolerance)) return 0;
    r[3] = valeur_reel(k);
    r[4] = valeur_reel(x);
    return 1;
}

static int chaque_suivant(Valeur *r) {
    int64_t i = r[1].comme.entier;
    if (r[0].type == V_LISTE) {
        if (i >= r[0].comme.liste->compte) return 0;
        r[4] = r[0].comme.liste->elements[i];
        r[1].comme.entier = i + 1;
        return 1;
    }
    Texte *t = texte_entete(r[0].comme.texte);
    if ((size_t)i >= t->octets) return 0;
    int32_t code;
    int n = utf8_lire(t->donnees + i, t->octets - (size_t)i, &code);
    r[4] = valeur_texte_n(t->donnees + i, (size_t)n);
    r[1].comme.entier = i + n;
    return 1;
}

/* Appel fait par la machine elle-meme : ce qu'il faut retrouver au retour. */
typedef struct {
    Code *code;
    const Instr *i;
    Environnement *env;
    int base, sommet;
    int objet; /* place de l'objet en construction, -1 pour un appel ordinaire */
    Appel appel;
} Cadre;
static Cadre *g_cadres = NULL;
int g_nb_cadres = 0;

/* Reserve les registres et renvoie le nouveau sommet. */
static inline int installer_registres(Code *code, int base, int nb_args) {
    int sommet = base + code->nb_registres;
    if (sommet > RACINES_MAX) memoire_pile_racines_pleine();
    for (int i = base + nb_args; i < sommet; i++) g_racines[i] = valeur_rien();
    /* Ne jamais descendre sous le sommet de l'appelant : ses cases mortes
       doivent rester marquees tant qu'elles peuvent redevenir visibles. */
    if (sommet > g_nb_racines) g_nb_racines = sommet;
    return g_nb_racines;
}

static Resultat tourner(Code *code, Environnement *env, int base, int depart, int sommet, int racines);

Resultat machine_executer(Code *code, Environnement *env, int base, int nb_args, int ligne) {
    pile_verifier(ligne);
    int racines = g_nb_racines, sommet = installer_registres(code, base, nb_args);
    memoire_point_sur();
    return tourner(code, env, base, 0, sommet, racines);
}

Resultat machine_reprendre(Code *code, Environnement *env, int base, int debut) {
    pile_verifier(code->instrs[debut].n->ligne);
    return tourner(code, env, base, debut, g_nb_racines, g_nb_racines);
}

static inline double en_reel(const Valeur *v) { return v->type == V_ENTIER ? (double)v->comme.entier : v->comme.reel; }
#define NOMBRE(v) ((v)->type == V_ENTIER || (v)->type == V_REEL)

/* Egalite la plus courante sans appel ; les autres passent par valeur_egales. */
static inline int egaux(const Valeur *g, const Valeur *d) {
    if (g->type == V_TEXTE && d->type == V_TEXTE) return textes_egaux(g->comme.texte, d->comme.texte);
    if (g->type == V_RIEN || d->type == V_RIEN) return g->type == d->type;
    return valeur_egales(*g, *d);
}

static Resultat tourner(Code *code, Environnement *env, int base, int depart, int sommet, int racines) {
    static const void *const etiquettes[] = {
#define X(nom) &&L_##nom,
        OPS(X)
#undef X
    };
    Valeur *r = g_racines + base;
    const Valeur *constantes = code->constantes;
    const Instr *debut = code->instrs, *i = debut + depart;
    const int cadres = g_nb_cadres;
    Resultat resultat = {STATUT_NORMAL, valeur_rien()};

#define SUITE do { i++; goto *etiquettes[i->op]; } while (0)
#define ALLER(cible) do { i = debut + (cible); goto *etiquettes[i->op]; } while (0)
#define RK(x) ((x) >= 0 ? &r[x] : &constantes[-1 - (x)])
#define LENT (g_ligne = i->n->ligne)
    goto *etiquettes[i->op];

    L_COPIER: texte_partager(r[i->b]); r[i->a] = r[i->b]; SUITE;
    L_CONSTANTE: r[i->a] = constantes[i->b]; SUITE;
    L_LIRE_NOM: {
        Valeur *v = environnement_chercher_cache(env, i->n->nom, &i->n->cache_niveau, &i->n->cache_indice);
        if (!v) inconnu("variable inconnue", i, r, env);
        texte_partager(*v);
        r[i->a] = *v;
        SUITE;
    }
    L_ECRIRE_NOM: {
        Valeur *v = environnement_chercher_cache(env, i->n->nom, &i->n->cache_niveau, &i->n->cache_indice);
        if (!v) inconnu("impossible d'assigner, variable non declaree (ecrire 'soit' la premiere fois)", i, r, env);
        texte_partager(r[i->a]);
        *v = r[i->a];
        SUITE;
    }
    L_AJOUTER_NOM: {
        Valeur *v = environnement_chercher_cache(env, i->n->nom, &i->n->cache_niveau, &i->n->cache_indice);
        if (!v) inconnu("variable inconnue", i, r, env);
        const Valeur *d = RK(i->a);
        int64_t z;
        if (v->type == V_ENTIER && d->type == V_ENTIER && !__builtin_add_overflow(v->comme.entier, d->comme.entier, &z)) v->comme.entier = z;
        else if (v->type == V_REEL && NOMBRE(d)) v->comme.reel += en_reel(d);
        else { LENT; *v = v->type == V_TEXTE ? texte_joindre(*v, *d) : appliquer(OP_PLUS, *v, *d, i->n->ligne); }
        SUITE;
    }
    L_JOINDRE: LENT; r[i->a] = texte_joindre(r[i->a], r[i->b]); SUITE;
    L_JOINDRE_NOM: {
        Valeur *v = environnement_chercher_cache(env, i->n->nom, &i->n->cache_niveau, &i->n->cache_indice);
        LENT;
        /* un nom importe depuis la compilation a pu remplacer un natif du coeur, et changer v */
        if (!v) inconnu("variable inconnue", i, r, env);
        *v = v->type == V_TEXTE ? texte_joindre(*v, r[i->a]) : appliquer(OP_PLUS, *v, r[i->a], i->n->ligne);
        SUITE;
    }
    L_SAUF_TEXTE: if (r[i->b].type == V_TEXTE) SUITE; ALLER(i->a);
    L_SAUF_TEXTE_NOM: {
        Valeur *v = environnement_chercher_cache(env, i->n->nom, &i->n->cache_niveau, &i->n->cache_indice);
        if (v && v->type == V_TEXTE) SUITE;
        ALLER(i->a);
    }
    L_OPPOSE: r[i->a] = oppose(r[i->b], i->n->ligne); SUITE;
    L_NON: r[i->a] = valeur_booleen(!valeur_est_vraie(r[i->b])); SUITE;

#define ARITHMETIQUE(nom, fonction, signe, reste) \
    L_##nom: { \
        const Valeur *g = &r[i->b], *d = RK(i->c); \
        int64_t z; \
        if (g->type == V_ENTIER && d->type == V_ENTIER) { \
            if (!fonction(g->comme.entier, d->comme.entier, &z)) { r[i->a] = valeur_entier(z); SUITE; } \
        } else if (NOMBRE(g) && NOMBRE(d)) { \
            r[i->a] = valeur_reel(en_reel(g) signe en_reel(d)); \
            SUITE; \
        } \
        LENT; \
        reste \
        r[i->a] = appliquer(OP_##nom, *g, *d, i->n->ligne); \
        SUITE; \
    }
    ARITHMETIQUE(PLUS, __builtin_add_overflow, +, if (i->prend && g->type == V_TEXTE) { r[i->a] = texte_joindre(*g, *d); SUITE; })
    ARITHMETIQUE(MOINS, __builtin_sub_overflow, -, )
    ARITHMETIQUE(FOIS, __builtin_mul_overflow, *, )
    L_DIVISE: {
        const Valeur *g = &r[i->b], *d = RK(i->c);
        if (NOMBRE(g) && NOMBRE(d) && en_reel(d) != 0.0) r[i->a] = valeur_reel(en_reel(g) / en_reel(d));
        else { LENT; r[i->a] = appliquer(OP_DIVISE, *g, *d, i->n->ligne); }
        SUITE;
    }
    L_MODULO: {
        const Valeur *g = &r[i->b], *d = RK(i->c);
        if (g->type == V_ENTIER && d->type == V_ENTIER && g->comme.entier >= 0 && d->comme.entier > 0) {
            r[i->a] = valeur_entier(g->comme.entier % d->comme.entier);
        } else {
            LENT;
            r[i->a] = appliquer(OP_MODULO, *g, *d, i->n->ligne);
        }
        SUITE;
    }

#define COMPARAISON(nom, signe, autres) \
    L_##nom: { \
        const Valeur *g = &r[i->b], *d = RK(i->c); \
        if (g->type == V_ENTIER && d->type == V_ENTIER) r[i->a] = valeur_booleen(g->comme.entier signe d->comme.entier); \
        else if (NOMBRE(g) && NOMBRE(d)) r[i->a] = valeur_booleen(en_reel(g) signe en_reel(d)); \
        else { LENT; r[i->a] = valeur_booleen(autres); } \
        SUITE; \
    } \
    L_SAUF_##nom: { \
        const Valeur *g = &r[i->b], *d = RK(i->c); \
        int vrai; \
        if (g->type == V_ENTIER && d->type == V_ENTIER) vrai = g->comme.entier signe d->comme.entier; \
        else if (NOMBRE(g) && NOMBRE(d)) vrai = en_reel(g) signe en_reel(d); \
        else { LENT; vrai = autres; } \
        if (vrai) SUITE; \
        ALLER(i->a); \
    }
    COMPARAISON(EGAL, ==, egaux(g, d))
    COMPARAISON(DIFFERENT, !=, !egaux(g, d))
    COMPARAISON(INF, <, appliquer(OP_INF, *g, *d, i->n->ligne).comme.booleen)
    COMPARAISON(SUP, >, appliquer(OP_SUP, *g, *d, i->n->ligne).comme.booleen)
    COMPARAISON(INF_EGAL, <=, appliquer(OP_INF_EGAL, *g, *d, i->n->ligne).comme.booleen)
    COMPARAISON(SUP_EGAL, >=, appliquer(OP_SUP_EGAL, *g, *d, i->n->ligne).comme.booleen)

    L_SAUT: ALLER(i->a);
    L_SAUT_ARRIERE: memoire_point_sur(); ALLER(i->a);
    L_SI_FAUX: if (r[i->b].type == V_BOOLEEN ? r[i->b].comme.booleen : valeur_est_vraie(r[i->b])) SUITE; ALLER(i->a);
    L_SI_VRAI: if (!(r[i->b].type == V_BOOLEEN ? r[i->b].comme.booleen : valeur_est_vraie(r[i->b]))) SUITE; ALLER(i->a);

    L_LISTE: LENT; r[i->a] = valeur_liste_vide(); SUITE;
    L_LISTE_AJOUTER: texte_partager(r[i->b]); liste_ajoute(r[i->a].comme.liste, r[i->b]); SUITE;
    L_DICO: LENT; r[i->a] = valeur_dico_vide(); SUITE;
    L_DICO_CLE: exiger_cle(r[i->a], i->n->ligne); SUITE;
    L_DICO_DEFINIR: texte_partager(r[i->b]); texte_partager(r[i->c]); dico_definir(r[i->a].comme.dico, r[i->b], r[i->c]); SUITE;
    L_TEXTE_VIDE: LENT; r[i->a] = valeur_texte_tampon(); SUITE;
    L_TEXTE_JOINDRE: LENT; r[i->a] = texte_joindre(r[i->a], r[i->b]); SUITE;

    L_LIRE_INDEX: {
        const Valeur *g = &r[i->b], *d = RK(i->c);
        if (g->type == V_LISTE && d->type == V_ENTIER && d->comme.entier >= 0 && d->comme.entier < g->comme.liste->compte) {
            r[i->a] = g->comme.liste->elements[d->comme.entier];
        } else {
            if (g->type == V_DICO && dico_cle_valide(*d)) {
                Valeur *v = dico_chercher(g->comme.dico, *d);
                if (v) { r[i->a] = *v; SUITE; }
            } else if (g->type == V_TEXTE && d->type == V_ENTIER) {
                Texte *t = texte_entete(g->comme.texte);
                if (t->octets == t->caracteres && d->comme.entier >= 0 && d->comme.entier < (int64_t)t->octets) {
                    r[i->a] = valeur_texte_n(t->donnees + d->comme.entier, 1);
                    SUITE;
                }
            }
            LENT;
            r[i->a] = lire_index(*g, *d, i->n->ligne);
        }
        SUITE;
    }
    L_ECRIRE_INDEX: {
        const Valeur *g = &r[i->a], *d = &r[i->b];
        texte_partager(r[i->c]);
        if (g->type == V_LISTE && d->type == V_ENTIER && d->comme.entier >= 0 && d->comme.entier < g->comme.liste->compte) {
            g->comme.liste->elements[d->comme.entier] = r[i->c];
            SUITE;
        }
        texte_partager(*d);
        LENT;
        ecrire_index(*g, *d, r[i->c], i->n->ligne);
        SUITE;
    }
    L_OPERER: LENT; r[i->a] = appliquer(i->n->operateur, r[i->b], r[i->c], i->n->ligne); SUITE;
    L_LIRE_MEMBRE: LENT; r[i->a] = membre_de(r[i->b], i->n); SUITE;
    L_EXIGER_OBJET:
        if (r[i->a].type != V_OBJET) ecrire_membre(r[i->a], valeur_rien(), i->n);
        SUITE;
    L_ECRIRE_MEMBRE: LENT; ecrire_membre(r[i->a], r[i->b], i->n); SUITE;

    L_ESSAYER: {
        Valeur message;
        Resultat fait;
        LENT;
        int reussi = essayer(code, env, base, (int)(i - debut) + 1, &fait, &message);
        g_nb_racines = sommet;
        if (!reussi) { r[i->b] = message; ALLER(i->a); }
        if (fait.statut == STATUT_RETOURNE) { resultat = fait; goto retour; }
        if (fait.valeur.comme.entier >> 32) { /* sort aussi de l'essaie qui entoure celui-ci */
            fait.valeur.comme.entier -= (int64_t)1 << 32;
            return fait;
        }
        ALLER(fait.valeur.comme.entier);
    }
    L_QUITTER:
        resultat.statut = STATUT_SAUT;
        resultat.valeur = valeur_entier(i->a | (int64_t)(i->b - 1) << 32);
        return resultat;

    L_APPEL_COEUR: {
        Valeur *a = &r[i->b + 1];
        Noeud *n = i->n;
        if (appel_cherche_nom(n)) goto L_APPEL_NOM; /* un module importe depuis a pris ce nom */
        LENT;
        switch (i->c) {
            case COEUR_LONGUEUR:
                if (n->nb_enfants != 1) break;
                if (a->type == V_LISTE) { r[i->a] = valeur_entier(a->comme.liste->compte); SUITE; }
                if (a->type == V_TEXTE) { r[i->a] = valeur_entier(texte_entete(a->comme.texte)->caracteres); SUITE; }
                break;
            case COEUR_AJOUTE:
                if (n->nb_enfants != 2 || a->type != V_LISTE) break;
                texte_partager(a[1]);
                liste_ajoute(a->comme.liste, a[1]);
                r[i->a] = valeur_rien();
                SUITE;
            case COEUR_RETIRE:
                if (n->nb_enfants != 2 || a->type != V_LISTE || a[1].type != V_ENTIER) break;
                if (a[1].comme.entier != -1 || !a->comme.liste->compte) break;
                r[i->a] = a->comme.liste->elements[--a->comme.liste->compte];
                SUITE;
            case COEUR_OBTENIR: {
                if (n->nb_enfants != 3 || a->type != V_DICO || !dico_cle_valide(a[1])) break;
                Valeur *v = dico_chercher(a->comme.dico, a[1]);
                if (!v) texte_partager(a[2]);
                r[i->a] = v ? *v : a[2];
                SUITE;
            }
            case COEUR_CONTIENT:
                if (n->nb_enfants != 2) break;
                if (a->type == V_DICO && dico_cle_valide(a[1])) {
                    r[i->a] = valeur_booleen(dico_chercher(a->comme.dico, a[1]) != NULL);
                    SUITE;
                }
                if (a->type == V_LISTE && a[1].type == V_ENTIER) {
                    const Liste *l = a->comme.liste;
                    const int64_t x = a[1].comme.entier;
                    int k = 0;
                    while (k < l->compte && !(l->elements[k].type == V_ENTIER ? l->elements[k].comme.entier == x
                                              : l->elements[k].type == V_REEL && l->elements[k].comme.reel == (double)x)) k++;
                    r[i->a] = valeur_booleen(k < l->compte);
                    SUITE;
                }
                break;
            case COEUR_TEXTE:
                if (n->nb_enfants != 1 || a->type != V_ENTIER) break;
                {
                    char court[24];
                    int taille = entier_ecrire(a->comme.entier, court);
                    r[i->a] = valeur_texte_n(court, (size_t)taille);
                }
                SUITE;
            default: break;
        }
        r[i->a] = appeler_nom(n, NULL, base + i->b, env);
        g_nb_racines = sommet;
        SUITE;
    }

/* Entre dans une fonction compilee sans repasser par le C. */
#define ENTRER(f, nouvelle, nb, place) do { \
        FonctionVal *f_ = (f); \
        int base_ = (nouvelle), nb_ = (nb); \
        if (f_->noeud->enveloppe) { \
            r[i->a] = appeler_enveloppe(f_, f_->noeud->enveloppe, base_, i->n->ligne); \
            g_nb_racines = sommet; \
            SUITE; \
        } \
        if (g_nb_cadres >= CADRES_MAX) pile_epuisee(i->n->ligne); \
        if (!g_cadres) g_cadres = memoire_allouer(sizeof(Cadre) * CADRES_MAX); \
        Cadre *c_ = &g_cadres[g_nb_cadres]; \
        *c_ = (Cadre){code, i, env, base, sommet, (place), {f_->nom, i->n->ligne, g_source, g_appels}}; \
        code = f_->noeud->code; \
        base = base_; \
        env = f_->env_definition; \
        sommet = installer_registres(code, base, nb_); \
        g_nb_cadres++; \
        g_appels = &c_->appel; \
        g_source = f_->source; \
        r = g_racines + base; \
        constantes = code->constantes; \
        i = debut = code->instrs; \
        memoire_point_sur(); \
        goto *etiquettes[i->op]; \
    } while (0)

    {
        Valeur *cible;
    L_APPEL_REGISTRE:
        cible = &r[i->c];
        LENT;
        goto appel;
    L_APPEL_NOM: {
        Noeud *n = i->n;
        cible = appel_cherche_nom(n) ? environnement_chercher_cache(env, n->nom, &n->cache_niveau, &n->cache_indice) : NULL;
        LENT;
        if (!cible && appel_inconnu(n)) inconnu("fonction inconnue", i, r, env);
    }
    appel:;
        int nb = i->n->nb_enfants;
        if (cible && cible->type == V_FONCTION) {
            FonctionVal *f = cible->comme.fonction;
            if (nb == f->nb_parametres && machine_code_fonction(f->noeud)) {
                r[i->b] = *cible; /* garde la fonction en vie */
                ENTRER(f, base + i->b + 1, nb, -1);
            }
        } else if (cible && cible->type == V_CLASSE) {
            static const char *creer = NULL;
            if (!creer) creer = symbole_interner("creer", 5);
            Valeur *m = classe_methode(cible->comme.classe, creer);
            if (m && m->comme.fonction->nb_parametres == nb + 1 && machine_code_fonction(m->comme.fonction->noeud)
                && !m->comme.fonction->noeud->enveloppe
                && sommet + nb + 1 <= RACINES_MAX) {
                FonctionVal *f = m->comme.fonction;
                /* copie : 'creer' peut remplacer sa variable soi */
                r[i->b] = valeur_instance(cible->comme.classe);
                memcpy(g_racines + sommet, &r[i->b], sizeof(Valeur) * (size_t)(nb + 1));
                ENTRER(f, sommet, nb + 1, base + i->b);
            }
        }
        r[i->a] = appeler_nom(i->n, cible, base + i->b, env);
        g_nb_racines = sommet;
        SUITE;
    }
    L_PREPARER_MEMBRE: LENT; appel_membre_preparer(i->n, base + i->a); SUITE;
    L_APPEL_MEMBRE: {
        LENT;
        Valeur *f = &r[i->b + 1];
        if (f->type == V_FONCTION) {
            int objet = f[1].type == V_OBJET, nb = i->n->nb_enfants + objet;
            if (nb == f->comme.fonction->nb_parametres && machine_code_fonction(f->comme.fonction->noeud)) {
                ENTRER(f->comme.fonction, base + i->b + 3 - objet, nb, -1);
            }
        }
        r[i->a] = appeler_membre_pret(i->n, base + i->b);
        g_nb_racines = sommet;
        SUITE;
    }

    L_NOMBRE:
        if (!valeur_est_nombre(r[i->a])) erreur_levee_f(i->n->ligne, "une boucle 'pour' attend des nombres, pas %s", valeur_nom_type(r[i->a]));
        SUITE;
    L_POUR_DEBUT: {
        Valeur *p = &r[i->b];
        if (valeur_comme_reel(p[2]) == 0.0) erreur_lever(i->n->ligne, "le pas d'une boucle 'pour' ne peut pas etre zero");
        if (p[0].type == V_ENTIER && p[1].type == V_ENTIER && p[2].type == V_ENTIER) {
            p[3] = valeur_rien();
            if (p[2].comme.entier > 0 ? p[0].comme.entier > p[1].comme.entier : p[0].comme.entier < p[1].comme.entier) ALLER(i->a);
            p[4] = p[0];
        } else if (!pour_position(p, 0)) {
            ALLER(i->a);
        }
        SUITE;
    }
    L_POUR_SUITE: {
        Valeur *p = &r[i->b];
        memoire_point_sur();
        if (p[3].type == V_RIEN) {
            int64_t pas = p[2].comme.entier, x;
            if (__builtin_add_overflow(p[0].comme.entier, pas, &x) || (pas > 0 ? x > p[1].comme.entier : x < p[1].comme.entier)) SUITE;
            p[0].comme.entier = x;
            p[4] = p[0];
        } else if (!pour_position(p, p[3].comme.reel + 1)) {
            SUITE;
        }
        ALLER(i->a);
    }
    L_CHAQUE_DEBUT: {
        Valeur *p = &r[i->b];
        if (p[0].type == V_DICO) p[0] = cles_de(p[0], i->n->ligne);
        if (p[0].type != V_LISTE && p[0].type != V_TEXTE) {
            erreur_levee_f(i->n->ligne, "'pour chaque' attend une liste, un dictionnaire ou un texte, pas %s", valeur_nom_type(p[0]));
        }
        p[1] = valeur_entier(0);
        if (!chaque_suivant(p)) ALLER(i->a);
        SUITE;
    }
    L_CHAQUE_SUITE:
        memoire_point_sur();
        if (!chaque_suivant(&r[i->b])) SUITE;
        ALLER(i->a);

    L_AFFICHER:
        if (i->b > 0) putchar(' ');
        afficher_valeur(r[i->a]);
        SUITE;
    L_LIGNE_FINIE: putchar('\n'); SUITE;
    L_RETOUR:
        resultat.statut = STATUT_RETOURNE;
        resultat.valeur = *RK(i->a);
        texte_partager(resultat.valeur);
    retour:
    L_FIN:
        if (g_nb_cadres > cadres) {
            const Cadre *c = &g_cadres[--g_nb_cadres];
            code = c->code;
            i = c->i;
            env = c->env;
            base = c->base;
            g_nb_racines = sommet = c->sommet;
            g_source = c->appel.source;
            g_appels = c->appel.precedent;
            r = g_racines + base;
            constantes = code->constantes;
            debut = code->instrs;
            r[i->a] = c->objet >= 0 ? g_racines[c->objet] : resultat.valeur;
            resultat = (Resultat){STATUT_NORMAL, valeur_rien()};
            SUITE;
        }
        g_nb_racines = racines;
        return resultat;
}
