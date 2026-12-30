#include "texte.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RETRAIT 4

static void *memoire_reallouer(void *p, size_t n) {
    void *r = realloc(p, n ? n : 1);
    if (!r) abort();
    return r;
}
static void *memoire_allouer(size_t n) { return memoire_reallouer(NULL, n); }

/* ------------------------------------------------------------------ */
/* lignes                                                             */

static void ligne_reserver(Ligne *l, int n) {
    if (n <= l->cap) return;
    l->cap = n + n / 2 + 16;
    l->t = memoire_reallouer(l->t, (size_t)l->cap * sizeof(u16));
}

static void lignes_ouvrir(Texte *t, int ou, int combien) {
    if (t->nb + combien > t->cap) {
        t->cap = (t->nb + combien) * 2 + 16;
        t->lignes = memoire_reallouer(t->lignes, (size_t)t->cap * sizeof(Ligne));
    }
    memmove(t->lignes + ou + combien, t->lignes + ou, (size_t)(t->nb - ou) * sizeof(Ligne));
    memset(t->lignes + ou, 0, (size_t)combien * sizeof(Ligne));
    t->nb += combien;
}

static void lignes_fermer(Texte *t, int ou, int combien) {
    for (int i = 0; i < combien; i++) free(t->lignes[ou + i].t);
    memmove(t->lignes + ou, t->lignes + ou + combien, (size_t)(t->nb - ou - combien) * sizeof(Ligne));
    t->nb -= combien;
}

/* Change le document sans rien noter. Renvoie la fin du texte insere. */
static Pos changer(Texte *t, Pos a, Pos b, const u16 *s, int n) {
    int reste_n = t->lignes[b.l].n - b.c;
    u16 *reste = memoire_allouer((size_t)(reste_n + 1) * sizeof(u16));
    if (reste_n) memcpy(reste, t->lignes[b.l].t + b.c, (size_t)reste_n * sizeof(u16));
    if (b.l > a.l) lignes_fermer(t, a.l + 1, b.l - a.l);
    t->lignes[a.l].n = a.c;

    int nouvelles = 0;
    for (int i = 0; i < n; i++) nouvelles += s[i] == '\n';
    if (nouvelles) lignes_ouvrir(t, a.l + 1, nouvelles);
    Pos p = a;
    for (int i = 0; i <= n;) {
        int j = i;
        while (j < n && s[j] != '\n') j++;
        Ligne *l = &t->lignes[p.l];
        ligne_reserver(l, l->n + j - i);
        if (j > i) memcpy(l->t + l->n, s + i, (size_t)(j - i) * sizeof(u16));
        l->n += j - i;
        p.c = l->n;
        if (j == n) break;
        p.l++;
        p.c = 0;
        i = j + 1;
    }
    Ligne *l = &t->lignes[p.l];
    ligne_reserver(l, l->n + reste_n);
    if (reste_n) memcpy(l->t + l->n, reste, (size_t)reste_n * sizeof(u16));
    l->n += reste_n;
    free(reste);
    t->version++;
    return p;
}

/* Fins de ligne unifiees, tabulations en espaces, caracteres de controle retires. */
static u16 *nettoyer(const u16 *s, int n, int *taille) {
    u16 *r = memoire_allouer(((size_t)n * RETRAIT + 1) * sizeof(u16));
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] == '\r') { if (i + 1 >= n || s[i + 1] != '\n') r[k++] = '\n'; }
        else if (s[i] == '\t') for (int j = 0; j < RETRAIT; j++) r[k++] = ' ';
        else if (s[i] == '\n' || (s[i] >= 32 && s[i] != 0xFEFF)) r[k++] = s[i];
    }
    *taille = k;
    return r;
}

/* ------------------------------------------------------------------ */
/* document                                                           */

static void modifs_couper(Texte *t, int a_partir_de) {
    for (int i = a_partir_de; i < t->nb_modifs; i++) { free(t->modifs[i].avant); free(t->modifs[i].apres); }
    t->nb_modifs = a_partir_de;
}

void texte_liberer(Texte *t) {
    for (int i = 0; i < t->nb; i++) free(t->lignes[i].t);
    free(t->lignes);
    modifs_couper(t, 0);
    free(t->modifs);
    memset(t, 0, sizeof(*t));
}

void texte_charger(Texte *t, const u16 *s, int n) {
    texte_liberer(t);
    for (int i = 1; i < n && !t->crlf; i++) t->crlf = s[i] == '\n' && s[i - 1] == '\r';
    lignes_ouvrir(t, 0, 1);
    int k;
    u16 *propre = nettoyer(s, n, &k);
    changer(t, (Pos){0, 0}, (Pos){0, 0}, propre, k);
    free(propre);
}

void texte_ajouter(Texte *t, const u16 *s, int n, int lignes_max) {
    if (!t->nb) lignes_ouvrir(t, 0, 1);
    int k, suit = !texte_a_selection(t);
    u16 *propre = nettoyer(s, n, &k);
    Pos fin = {t->nb - 1, t->lignes[t->nb - 1].n};
    fin = changer(t, fin, fin, propre, k);
    free(propre);
    if (t->nb > lignes_max) {
        int trop = t->nb - lignes_max + lignes_max / 10;
        lignes_fermer(t, 0, trop);
        t->curseur.l -= trop;
        t->ancre.l -= trop;
        t->curseur = texte_borner(t, t->curseur);
        t->ancre = texte_borner(t, t->ancre);
    }
    if (suit) t->curseur = t->ancre = (Pos){t->nb - 1, t->lignes[t->nb - 1].n};
    t->version++;
}

int pos_comparer(Pos a, Pos b) { return a.l != b.l ? a.l - b.l : a.c - b.c; }
int texte_a_selection(const Texte *t) { return pos_comparer(t->curseur, t->ancre) != 0; }

void texte_bornes(const Texte *t, Pos *a, Pos *b) {
    int inverse = pos_comparer(t->curseur, t->ancre) < 0;
    *a = inverse ? t->curseur : t->ancre;
    *b = inverse ? t->ancre : t->curseur;
}

Pos texte_borner(const Texte *t, Pos p) {
    if (p.l < 0) return (Pos){0, 0};
    if (p.l >= t->nb) return (Pos){t->nb - 1, t->lignes[t->nb - 1].n};
    Ligne *l = &t->lignes[p.l];
    if (p.c < 0) p.c = 0;
    if (p.c > l->n) p.c = l->n;
    /* jamais au milieu d'une paire (caracteres au-dela de U+FFFF) */
    if (p.c > 0 && p.c < l->n && (l->t[p.c] & 0xFC00) == 0xDC00 && (l->t[p.c - 1] & 0xFC00) == 0xD800) p.c--;
    return p;
}

void texte_placer(Texte *t, Pos p, int etendre) {
    t->curseur = texte_borner(t, p);
    if (!etendre) t->ancre = t->curseur;
    t->colonne = t->curseur.c;
    t->fusion = 0;
}

void texte_tout_choisir(Texte *t) {
    t->ancre = (Pos){0, 0};
    t->curseur = (Pos){t->nb - 1, t->lignes[t->nb - 1].n};
    t->fusion = 0;
}

u16 *texte_extraire(const Texte *t, Pos a, Pos b, int *n) {
    size_t total = 1;
    for (int i = a.l; i <= b.l; i++) total += (size_t)t->lignes[i].n + 1;
    u16 *r = memoire_allouer(total * sizeof(u16));
    int k = 0;
    for (int i = a.l; i <= b.l; i++) {
        int de = i == a.l ? a.c : 0, a_ = i == b.l ? b.c : t->lignes[i].n;
        if (a_ > de) memcpy(r + k, t->lignes[i].t + de, (size_t)(a_ - de) * sizeof(u16));
        k += a_ - de;
        if (i < b.l) r[k++] = '\n';
    }
    r[k] = 0;
    if (n) *n = k;
    return r;
}

u16 *texte_tout(const Texte *t, int avec_crlf, int *n) {
    int k;
    u16 *s = texte_extraire(t, (Pos){0, 0}, (Pos){t->nb - 1, t->lignes[t->nb - 1].n}, &k);
    if (avec_crlf) {
        u16 *r = memoire_allouer(((size_t)k + (size_t)t->nb + 1) * sizeof(u16));
        int j = 0;
        for (int i = 0; i < k; i++) {
            if (s[i] == '\n') r[j++] = '\r';
            r[j++] = s[i];
        }
        r[j] = 0;
        free(s);
        s = r;
        k = j;
    }
    if (n) *n = k;
    return s;
}

/* ------------------------------------------------------------------ */
/* annulation                                                         */

void texte_grouper(Texte *t) { if (t->imbrication++ == 0) t->groupe++; }
void texte_degrouper(Texte *t) { t->imbrication--; }

void texte_remplacer(Texte *t, Pos a, Pos b, const u16 *s, int n) {
    a = texte_borner(t, a);
    b = texte_borner(t, b);
    if (pos_comparer(a, b) == 0 && n == 0) return;
    if (t->imbrication == 0) t->groupe++;
    if (t->sauve > t->ici) t->sauve = -1;
    modifs_couper(t, t->ici);

    /* la frappe continue d'un mot s'annule d'un coup */
    Modif *d = t->ici ? &t->modifs[t->ici - 1] : NULL;
    if (t->fusion && d && t->imbrication == 0 && t->sauve != t->ici && n == 1 && s[0] != '\n' && s[0] != ' ' &&
        pos_comparer(a, b) == 0 && pos_comparer(d->fin_apres, a) == 0 && d->n_apres > 0) {
        d->apres = memoire_reallouer(d->apres, (size_t)(d->n_apres + 1) * sizeof(u16));
        d->apres[d->n_apres++] = s[0];
        d->fin_apres = changer(t, a, b, s, n);
        t->curseur = t->ancre = d->fin_apres;
        t->colonne = t->curseur.c;
        return;
    }

    if (t->nb_modifs == t->cap_modifs) {
        t->cap_modifs = t->cap_modifs * 2 + 32;
        t->modifs = memoire_reallouer(t->modifs, (size_t)t->cap_modifs * sizeof(Modif));
    }
    Modif *m = &t->modifs[t->nb_modifs++];
    m->debut = a;
    m->fin_avant = b;
    m->avant = texte_extraire(t, a, b, &m->n_avant);
    m->apres = memoire_allouer((size_t)(n + 1) * sizeof(u16));
    if (n) memcpy(m->apres, s, (size_t)n * sizeof(u16));
    m->n_apres = n;
    m->groupe = t->groupe;
    m->curseur = t->curseur;
    m->ancre = t->ancre;
    m->fin_apres = changer(t, a, b, s, n);
    t->ici = t->nb_modifs;
    t->curseur = t->ancre = m->fin_apres;
    t->colonne = t->curseur.c;
    t->fusion = 0;
}

int texte_annuler(Texte *t) {
    if (t->ici == 0) return 0;
    int groupe = t->modifs[t->ici - 1].groupe;
    while (t->ici > 0 && t->modifs[t->ici - 1].groupe == groupe) {
        Modif *m = &t->modifs[--t->ici];
        changer(t, m->debut, m->fin_apres, m->avant, m->n_avant);
        t->curseur = m->curseur;
        t->ancre = m->ancre;
    }
    t->colonne = t->curseur.c;
    t->fusion = 0;
    return 1;
}

int texte_retablir(Texte *t) {
    if (t->ici == t->nb_modifs) return 0;
    int groupe = t->modifs[t->ici].groupe;
    while (t->ici < t->nb_modifs && t->modifs[t->ici].groupe == groupe) {
        Modif *m = &t->modifs[t->ici++];
        t->curseur = t->ancre = changer(t, m->debut, m->fin_avant, m->apres, m->n_apres);
    }
    t->colonne = t->curseur.c;
    t->fusion = 0;
    return 1;
}

int texte_modifie(const Texte *t) { return t->ici != t->sauve; }
void texte_enregistre(Texte *t) { t->sauve = t->ici; t->fusion = 0; }

/* ------------------------------------------------------------------ */
/* frappe                                                             */

static int est_lettre(u16 c) { return (c < 128 && (isalnum(c) || c == '_')) || c >= 0xC0; }
static u16 fermante(u16 c) { return c == '(' ? ')' : c == '[' ? ']' : c == '{' ? '}' : c == '"' ? '"' : c == '\'' ? '\'' : 0; }
static u16 car(const Texte *t, Pos p) { return p.c >= 0 && p.c < t->lignes[p.l].n ? t->lignes[p.l].t[p.c] : 0; }

static int classe_en(const Texte *t, Pos p) {
    Ligne *l = &t->lignes[p.l];
    if (p.c < 0 || p.c >= l->n) return C_NORMAL;
    uint8_t *classes = memoire_allouer((size_t)l->n);
    texte_colorer(l->t, l->n, classes);
    int c = classes[p.c];
    free(classes);
    return c;
}

/* Le curseur est-il dans un texte ou un commentaire ? */
static int hors_code(const Texte *t, Pos p) {
    if (p.c == 0) return 0;
    int avant = classe_en(t, (Pos){p.l, p.c - 1});
    if (avant == C_COMMENTAIRE) return 1;
    if (avant != C_TEXTE) return 0;
    if (p.c < t->lignes[p.l].n) return classe_en(t, p) == C_TEXTE;
    /* fin de ligne : le texte est-il ferme ? */
    int guillemets = 0;
    u16 dernier = car(t, (Pos){p.l, p.c - 1});
    for (int i = 0; i < p.c; i++) guillemets += t->lignes[p.l].t[i] == dernier;
    return !(dernier == '"' || dernier == '\'') || guillemets % 2;
}

void texte_taper(Texte *t, u16 c) {
    Pos a, b;
    texte_bornes(t, &a, &b);
    u16 f = fermante(c);
    if (pos_comparer(a, b) != 0) {
        if (f) { /* entourer la selection */
            int n;
            u16 *s = texte_extraire(t, a, b, &n), *r = memoire_allouer((size_t)(n + 2) * sizeof(u16));
            r[0] = c;
            memcpy(r + 1, s, (size_t)n * sizeof(u16));
            r[n + 1] = f;
            texte_remplacer(t, a, b, r, n + 2);
            t->ancre = (Pos){a.l, a.c + 1};
            t->curseur = (Pos){b.l, a.l == b.l ? b.c + 1 : b.c};
            free(s);
            free(r);
            return;
        }
        texte_remplacer(t, a, b, &c, 1);
        return;
    }
    u16 suivant = car(t, a), precedent = car(t, (Pos){a.l, a.c - 1});
    if ((c == ')' || c == ']' || c == '}' || c == '"' || c == '\'') && suivant == c && precedent != '\\') {
        t->curseur = t->ancre = (Pos){a.l, a.c + 1}; /* deja la : passer par-dessus */
        t->colonne = t->curseur.c;
        t->fusion = 0;
        return;
    }
    int guillemet = c == '"' || c == '\'';
    int place = suivant == 0 || suivant == ' ' || suivant == ')' || suivant == ']' || suivant == '}' || suivant == ',' || suivant == ':';
    if (f && place && !hors_code(t, a) && !(guillemet && est_lettre(precedent) && precedent != 'f')) {
        u16 paire[2] = {c, f};
        texte_remplacer(t, a, a, paire, 2);
        t->curseur = t->ancre = (Pos){a.l, a.c + 1};
        t->colonne = t->curseur.c;
        return;
    }
    texte_remplacer(t, a, a, &c, 1);
    t->fusion = c != ' ';
}

void texte_coller(Texte *t, const u16 *s, int n) {
    Pos a, b;
    texte_bornes(t, &a, &b);
    int k;
    u16 *propre = nettoyer(s, n, &k);
    texte_remplacer(t, a, b, propre, k);
    free(propre);
}

static int retrait_de(const Texte *t, int l) {
    int n = 0;
    while (n < t->lignes[l].n && t->lignes[l].t[n] == ' ') n++;
    return n;
}

static int commence_par(const Texte *t, int l, const char *mot) {
    int d = retrait_de(t, l), n = (int)strlen(mot);
    if (t->lignes[l].n - d < n) return 0;
    for (int i = 0; i < n; i++) if (t->lignes[l].t[d + i] != (u16)mot[i]) return 0;
    return !est_lettre(car(t, (Pos){l, d + n}));
}

void texte_entree(Texte *t) {
    Pos a, b;
    texte_bornes(t, &a, &b);
    int retrait = retrait_de(t, a.l);
    if (retrait > a.c) retrait = a.c;
    int i = a.c - 1;
    while (i >= 0 && t->lignes[a.l].t[i] == ' ') i--;
    int bloc = i >= 0 && t->lignes[a.l].t[i] == ':' && !hors_code(t, (Pos){a.l, i + 1});
    if (bloc) retrait += RETRAIT;
    else if (retrait >= RETRAIT && a.c == t->lignes[a.l].n &&
             (commence_par(t, a.l, "retourne") || commence_par(t, a.l, "arrete") || commence_par(t, a.l, "continue"))) retrait -= RETRAIT;
    u16 ouvrante = i >= 0 ? t->lignes[a.l].t[i] : 0;
    int entre = (ouvrante == '(' || ouvrante == '[' || ouvrante == '{') && pos_comparer(a, b) == 0 && car(t, a) == fermante(ouvrante);
    int interieur = entre ? retrait + RETRAIT : retrait;
    int n = 1 + interieur + (entre ? 1 + retrait : 0);
    u16 *s = memoire_allouer((size_t)n * sizeof(u16));
    for (int k = 0; k < n; k++) s[k] = ' ';
    s[0] = '\n';
    if (entre) s[1 + interieur] = '\n';
    texte_remplacer(t, a, b, s, n);
    free(s);
    if (entre) texte_placer(t, (Pos){a.l + 1, interieur}, 0);
}

static void lignes_choisies(const Texte *t, int *de, int *a) {
    Pos x, y;
    texte_bornes(t, &x, &y);
    *de = x.l;
    *a = y.l > x.l && y.c == 0 ? y.l - 1 : y.l;
}

/* Insere ou retire des caracteres en debut de ligne en gardant la selection. */
static void decaler(Texte *t, int l, int c, int retirer, const u16 *s, int n) {
    Pos cur = t->curseur, anc = t->ancre;
    texte_remplacer(t, (Pos){l, c}, (Pos){l, c + retirer}, s, n);
    Pos *p[2] = {&cur, &anc};
    for (int i = 0; i < 2; i++) {
        if (p[i]->l != l || p[i]->c < c || (p[i]->c == 0 && c == 0)) continue;
        p[i]->c += n - (p[i]->c - c < retirer ? p[i]->c - c : retirer);
    }
    t->curseur = texte_borner(t, cur);
    t->ancre = texte_borner(t, anc);
    t->colonne = t->curseur.c;
}

void texte_tabulation(Texte *t, int retirer) {
    static const u16 espaces[RETRAIT] = {' ', ' ', ' ', ' '};
    int de, a;
    lignes_choisies(t, &de, &a);
    if (!retirer && (de == a || !texte_a_selection(t))) {
        Pos x, y;
        texte_bornes(t, &x, &y);
        texte_remplacer(t, x, y, espaces, RETRAIT - x.c % RETRAIT);
        return;
    }
    texte_grouper(t);
    for (int l = de; l <= a; l++) {
        if (!retirer && t->lignes[l].n) decaler(t, l, 0, 0, espaces, RETRAIT);
        int r = retrait_de(t, l);
        if (retirer && r) decaler(t, l, 0, r % RETRAIT ? r % RETRAIT : RETRAIT, NULL, 0);
    }
    texte_degrouper(t);
}

static Pos voisin(const Texte *t, Pos p, int sens, int mot) {
    if (sens < 0 && p.c == 0) return p.l ? (Pos){p.l - 1, t->lignes[p.l - 1].n} : p;
    if (sens > 0 && p.c == t->lignes[p.l].n) return p.l + 1 < t->nb ? (Pos){p.l + 1, 0} : p;
    if (!mot) {
        Pos q = {p.l, p.c + sens};
        if (sens > 0 && (car(t, p) & 0xFC00) == 0xD800) q.c++;
        return texte_borner(t, q);
    }
    int d = sens < 0 ? -1 : 0;
    while (p.c + d >= 0 && p.c < t->lignes[p.l].n + (sens < 0) && car(t, (Pos){p.l, p.c + d}) == ' ') p.c += sens;
    u16 c = car(t, (Pos){p.l, p.c + d});
    if (!c) return texte_borner(t, p);
    int lettre = est_lettre(c);
    while ((c = car(t, (Pos){p.l, p.c + d})) != 0 && c != ' ' && est_lettre(c) == lettre) p.c += sens;
    return texte_borner(t, p);
}

void texte_effacer(Texte *t, int avant, int mot) {
    Pos a, b;
    texte_bornes(t, &a, &b);
    if (pos_comparer(a, b) == 0) {
        if (avant) b = voisin(t, a, 1, mot);
        else {
            Pos g = voisin(t, a, -1, mot);
            int r = retrait_de(t, a.l);
            u16 ouvrante = car(t, (Pos){a.l, a.c - 1});
            if (!mot && a.c > 0 && a.c <= r) g.c = (a.c - 1) / RETRAIT * RETRAIT; /* un cran de retrait */
            else if (!mot && fermante(ouvrante) && car(t, a) == fermante(ouvrante)) b.c++; /* paire vide */
            a = g;
        }
    }
    texte_remplacer(t, a, b, NULL, 0);
}

void texte_deplacer(Texte *t, int direction, int mot, int etendre, int lignes) {
    Pos p = t->curseur;
    int colonne = t->colonne;
    Pos a, b;
    texte_bornes(t, &a, &b);
    int selection = pos_comparer(a, b) != 0 && !etendre;
    switch (direction) {
        case D_GAUCHE: p = selection && !mot ? a : voisin(t, p, -1, mot); break;
        case D_DROITE: p = selection && !mot ? b : voisin(t, p, 1, mot); break;
        case D_HAUT: case D_BAS:
            p.l += direction == D_HAUT ? -lignes : lignes;
            if (p.l < 0) { p = (Pos){0, 0}; colonne = 0; }
            else if (p.l >= t->nb) { p = (Pos){t->nb - 1, t->lignes[t->nb - 1].n}; colonne = p.c; }
            else p.c = colonne;
            break;
        case D_DEBUT: {
            if (mot) { p = (Pos){0, 0}; break; }
            int r = retrait_de(t, p.l);
            p.c = p.c == r ? 0 : r;
            break;
        }
        case D_FIN:
            if (mot) p.l = t->nb - 1;
            p.c = t->lignes[p.l].n;
            break;
    }
    texte_placer(t, p, etendre);
    if (direction == D_HAUT || direction == D_BAS) t->colonne = colonne;
}

void texte_choisir_mot(Texte *t, Pos p) {
    p = texte_borner(t, p);
    int a = p.c, b = p.c;
    while (a > 0 && est_lettre(car(t, (Pos){p.l, a - 1}))) a--;
    while (est_lettre(car(t, (Pos){p.l, b}))) b++;
    if (a == b && b < t->lignes[p.l].n) b++;
    t->ancre = (Pos){p.l, a};
    t->curseur = (Pos){p.l, b};
    t->colonne = b;
    t->fusion = 0;
}

void texte_commenter(Texte *t) {
    static const u16 diese[2] = {'#', ' '};
    int de, a, retrait = 1 << 30, tout = 1, code = 0;
    lignes_choisies(t, &de, &a);
    for (int l = de; l <= a; l++) {
        int r = retrait_de(t, l);
        if (r == t->lignes[l].n) continue;
        code = 1;
        if (r < retrait) retrait = r;
        if (t->lignes[l].t[r] != '#') tout = 0;
    }
    if (!code) return;
    texte_grouper(t);
    for (int l = de; l <= a; l++) {
        int r = retrait_de(t, l);
        if (r == t->lignes[l].n) continue;
        if (tout) decaler(t, l, r, car(t, (Pos){l, r + 1}) == ' ' ? 2 : 1, NULL, 0);
        else decaler(t, l, retrait, 0, diese, 2);
    }
    texte_degrouper(t);
}

void texte_dupliquer(Texte *t) {
    int de, a, n;
    lignes_choisies(t, &de, &a);
    Pos cur = t->curseur, anc = t->ancre;
    u16 *s = texte_extraire(t, (Pos){de, 0}, (Pos){a, t->lignes[a].n}, &n);
    u16 *r = memoire_allouer((size_t)(n + 1) * sizeof(u16));
    r[0] = '\n';
    memcpy(r + 1, s, (size_t)n * sizeof(u16));
    texte_remplacer(t, (Pos){a, t->lignes[a].n}, (Pos){a, t->lignes[a].n}, r, n + 1);
    free(s);
    free(r);
    int k = a - de + 1;
    t->curseur = (Pos){cur.l + k, cur.c};
    t->ancre = (Pos){anc.l + k, anc.c};
    t->colonne = cur.c;
}

void texte_bouger_lignes(Texte *t, int sens) {
    int de, a, n;
    lignes_choisies(t, &de, &a);
    if (sens < 0 ? de == 0 : a == t->nb - 1) return;
    Pos cur = t->curseur, anc = t->ancre;
    int autre = sens < 0 ? de - 1 : a + 1, haut = sens < 0 ? de - 1 : de, bas = sens < 0 ? a : a + 1;
    int no;
    u16 *s = texte_extraire(t, (Pos){de, 0}, (Pos){a, t->lignes[a].n}, &n);
    u16 *o = texte_extraire(t, (Pos){autre, 0}, (Pos){autre, t->lignes[autre].n}, &no);
    u16 *r = memoire_allouer((size_t)(n + no + 1) * sizeof(u16));
    const u16 *x = sens < 0 ? s : o, *y = sens < 0 ? o : s;
    int nx = sens < 0 ? n : no, ny = sens < 0 ? no : n;
    memcpy(r, x, (size_t)nx * sizeof(u16));
    r[nx] = '\n';
    memcpy(r + nx + 1, y, (size_t)ny * sizeof(u16));
    texte_remplacer(t, (Pos){haut, 0}, (Pos){bas, t->lignes[bas].n}, r, n + no + 1);
    free(s);
    free(o);
    free(r);
    t->curseur = texte_borner(t, (Pos){cur.l + sens, cur.c});
    t->ancre = texte_borner(t, (Pos){anc.l + sens, anc.c});
    t->colonne = t->curseur.c;
}

void texte_supprimer_lignes(Texte *t) {
    int de, a, c = t->curseur.c;
    lignes_choisies(t, &de, &a);
    Pos x = {de, 0}, y = {a + 1, 0};
    if (a == t->nb - 1) {
        y = (Pos){a, t->lignes[a].n};
        if (de > 0) x = (Pos){de - 1, t->lignes[de - 1].n};
    }
    texte_remplacer(t, x, y, NULL, 0);
    texte_placer(t, (Pos){de < t->nb ? de : t->nb - 1, c}, 0);
}

/* ------------------------------------------------------------------ */
/* recherche                                                          */

int texte_paire(const Texte *t, Pos p, Pos *a, Pos *b) {
    static const char ouvrantes[] = "([{", fermantes[] = ")]}";
    for (int essai = 0; essai < 2; essai++) {
        Pos q = {p.l, p.c - essai};
        u16 c = car(t, q);
        const char *o = c && c < 128 ? strchr(ouvrantes, c) : NULL, *f = c && c < 128 ? strchr(fermantes, c) : NULL;
        if ((!o && !f) || classe_en(t, q) == C_TEXTE || classe_en(t, q) == C_COMMENTAIRE) continue;
        int sens = o ? 1 : -1, profondeur = 0;
        for (int l = q.l; l >= 0 && l < t->nb && abs(l - q.l) < 2000; l += sens) {
            Ligne *ligne = &t->lignes[l];
            uint8_t *classes = memoire_allouer((size_t)ligne->n + 1);
            texte_colorer(ligne->t, ligne->n, classes);
            for (int i = l == q.l ? q.c : sens > 0 ? 0 : ligne->n - 1; i >= 0 && i < ligne->n; i += sens) {
                u16 x = ligne->t[i];
                if (classes[i] == C_TEXTE || classes[i] == C_COMMENTAIRE || x >= 128 || !x) continue;
                if (strchr(ouvrantes, x)) profondeur += sens;
                else if (strchr(fermantes, x)) profondeur -= sens;
                else continue;
                if (profondeur == 0) {
                    *a = q;
                    *b = (Pos){l, i};
                    free(classes);
                    return 1;
                }
            }
            free(classes);
        }
    }
    return 0;
}

static u16 minuscule(u16 c) {
    if (c < 128) return (u16)tolower(c);
    return c >= 0xC0 && c <= 0xDE && c != 0xD7 ? (u16)(c + 32) : c == 0x152 ? 0x153 : c;
}

static int correspond_ici(const Ligne *l, int c, const u16 *m, int n, int casse) {
    if (c < 0 || c + n > l->n) return 0;
    for (int i = 0; i < n; i++) if (casse ? l->t[c + i] != m[i] : minuscule(l->t[c + i]) != minuscule(m[i])) return 0;
    return 1;
}

int texte_chercher(const Texte *t, const u16 *motif, int n, Pos depuis, int sens, int casse, Pos *a, Pos *b) {
    if (n <= 0) return 0;
    for (int k = 0; k <= t->nb; k++) {
        int l = ((depuis.l + sens * k) % t->nb + t->nb) % t->nb;
        const Ligne *ligne = &t->lignes[l];
        int c = k == 0 ? (sens > 0 ? depuis.c : depuis.c - 1) : sens > 0 ? 0 : ligne->n - n;
        if (c > ligne->n - n && sens < 0) c = ligne->n - n;
        for (; c >= 0 && c + n <= ligne->n; c += sens) {
            if (!correspond_ici(ligne, c, motif, n, casse)) continue;
            *a = (Pos){l, c};
            *b = (Pos){l, c + n};
            return 1;
        }
    }
    return 0;
}

int texte_remplacer_tout(Texte *t, const u16 *motif, int n, const u16 *par, int np, int casse) {
    if (n <= 0) return 0;
    int nb = 0;
    Pos garde = t->curseur;
    texte_grouper(t);
    for (int l = 0; l < t->nb; l++) {
        for (int c = 0; c + n <= t->lignes[l].n;) {
            if (!correspond_ici(&t->lignes[l], c, motif, n, casse)) { c++; continue; }
            texte_remplacer(t, (Pos){l, c}, (Pos){l, c + n}, par, np);
            l = t->curseur.l; /* apres le texte mis, qui peut contenir le motif */
            c = t->curseur.c;
            nb++;
        }
    }
    texte_degrouper(t);
    texte_placer(t, garde, 0);
    return nb;
}

/* ------------------------------------------------------------------ */
/* coloration                                                         */

static const char *const MOTS_CLES[] = {
    "soit", "affiche", "demande", "si", "alors", "sinon", "tantque", "pour", "de", "jusqua", "pas", "chaque", "dans", "fonction",
    "retourne", "et", "ou", "non", "arrete", "continue", "importe", "comme", "classe", "essaie", "attrape"};
static const char *const CONSTANTES[] = {"vrai", "faux", "rien"};
#define NB(x) (int)(sizeof(x) / sizeof((x)[0]))

static int parmi(const u16 *s, int n, const char *const *mots, int nb) {
    for (int i = 0; i < nb; i++) {
        int k = 0;
        while (k < n && mots[i][k] && (u16)mots[i][k] == s[k]) k++;
        if (k == n && !mots[i][k]) return 1;
    }
    return 0;
}

static void colorer(const u16 *s, int n, uint8_t *classes, int profondeur) {
    int importe = 0;
    for (int i = 0; i < n;) {
        u16 c = s[i];
        if (c == '#') { memset(classes + i, C_COMMENTAIRE, (size_t)(n - i)); return; }
        if (c == '"' || c == '\'') {
            int f = i > 0 && s[i - 1] == 'f' && (i < 2 || !est_lettre(s[i - 2]));
            int j = i + 1;
            if (f) classes[i - 1] = C_TEXTE;
            classes[i] = C_TEXTE;
            while (j < n) {
                if (s[j] == '\\' && j + 1 < n) { classes[j] = classes[j + 1] = C_CONSTANTE; j += 2; continue; }
                if (f && s[j] == '{' && j + 1 < n && s[j + 1] == '{') { classes[j] = classes[j + 1] = C_TEXTE; j += 2; continue; }
                if (f && s[j] == '{' && profondeur < 4) {
                    int k = j + 1, ouvertes = 1;
                    u16 dans = 0;
                    for (; k < n; k++) {
                        if (dans) { if (s[k] == dans) dans = 0; continue; }
                        if (s[k] == c) break;
                        if (s[k] == '"' || s[k] == '\'') dans = s[k];
                        else if (s[k] == '{') ouvertes++;
                        else if (s[k] == '}' && --ouvertes == 0) break;
                    }
                    classes[j] = C_OPERATEUR;
                    colorer(s + j + 1, k - j - 1, classes + j + 1, profondeur + 1);
                    j = k;
                    if (j < n && s[j] == '}') classes[j++] = C_OPERATEUR;
                    continue;
                }
                classes[j] = C_TEXTE;
                if (s[j++] == c) break;
            }
            i = j;
            continue;
        }
        if (c < 128 && isdigit(c)) {
            int j = i;
            while (j < n && ((s[j] < 128 && (isalnum(s[j]) || s[j] == '_')) || (s[j] == '.' && j + 1 < n && s[j + 1] < 128 && isdigit(s[j + 1])))) j++;
            memset(classes + i, C_NOMBRE, (size_t)(j - i));
            i = j;
            continue;
        }
        if (est_lettre(c)) {
            int j = i;
            while (j < n && est_lettre(s[j])) j++;
            int membre = i > 0 && s[i - 1] == '.', k = j, classe = C_NORMAL;
            while (k < n && s[k] == ' ') k++;
            if (!membre && parmi(s + i, j - i, MOTS_CLES, NB(MOTS_CLES))) {
                classe = C_MOT_CLE;
                importe = parmi(s + i, j - i, &MOTS_CLES[20], 1);
            } else if (!membre && parmi(s + i, j - i, CONSTANTES, NB(CONSTANTES))) classe = C_CONSTANTE;
            else if (importe) { classe = C_MODULE; importe = 0; }
            else if (j < n && s[j] == '(') classe = C_FONCTION;
            else if (!membre && j < n && s[j] == '.') classe = C_MODULE;
            memset(classes + i, classe, (size_t)(j - i));
            i = j;
            continue;
        }
        classes[i++] = c < 128 && strchr("+-*/%=<>!", c) ? C_OPERATEUR : C_NORMAL;
    }
}

void texte_colorer(const u16 *s, int n, uint8_t *classes) {
    if (n) colorer(s, n, classes, 0);
}

/* ------------------------------------------------------------------ */
/* propositions                                                       */

static void en_utf8(const u16 *s, int n, char *d, int taille) {
    int k = 0;
    for (int i = 0; i < n && k + 4 < taille; i++) {
        uint32_t c = s[i];
        if ((c & 0xFC00) == 0xD800 && i + 1 < n) c = 0x10000 + ((c & 0x3FF) << 10) + (s[++i] & 0x3FFu);
        if (c < 0x80) d[k++] = (char)c;
        else if (c < 0x800) { d[k++] = (char)(0xC0 | c >> 6); d[k++] = (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { d[k++] = (char)(0xE0 | c >> 12); d[k++] = (char)(0x80 | (c >> 6 & 63)); d[k++] = (char)(0x80 | (c & 63)); }
        else { d[k++] = (char)(0xF0 | c >> 18); d[k++] = (char)(0x80 | (c >> 12 & 63)); d[k++] = (char)(0x80 | (c >> 6 & 63)); d[k++] = (char)(0x80 | (c & 63)); }
    }
    d[k] = '\0';
}

static int lettre8(char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80; }

static const struct { const char *nom, *detail; } NATIFS[] = {
    {"longueur", "(valeur)  Nombre d'éléments ou de lettres"}, {"ajoute", "(liste valeur)  Ajoute à la fin"},
    {"retire", "(liste position)  Retire un élément"}, {"contient", "(liste valeur)  Vrai si la valeur s'y trouve"},
    {"trier", "(liste)  Une copie triée"}, {"cles", "(dictionnaire)  La liste des clés"},
    {"valeurs", "(dictionnaire)  La liste des valeurs"}, {"obtenir", "(dictionnaire cle defaut)  La valeur, ou celle par défaut"},
    {"type", "(valeur)  Le nom du type"}, {"nombre", "(texte)  Convertit en nombre"}, {"texte", "(valeur)  Convertit en texte"},
    {"entier", "(valeur)  Convertit en entier"}, {"leve", "(message)  Déclenche une erreur"},
    {"arguments", "()  Ce qui suit le nom du programme"},
};
static const struct { const char *nom, *detail; } AIDE_MOTS[] = {
    {"affiche", "Écrit à l'écran"}, {"demande", "Pose une question"}, {"soit", "Crée une variable"}, {"si", "si ... alors:"},
    {"sinon", "Dans le cas contraire"}, {"tantque", "Répète tant que c'est vrai"}, {"pour", "pour i de 1 jusqua 10 alors:"},
    {"chaque", "pour chaque x dans liste alors:"}, {"fonction", "Crée une fonction"}, {"retourne", "Rend un résultat"},
    {"classe", "Crée une classe"}, {"importe", "Utilise un module"}, {"essaie", "Surveille les erreurs"}, {"attrape", "En cas d'erreur"},
    {"arrete", "Sort de la boucle"}, {"continue", "Passe au tour suivant"},
};

typedef struct { Proposition *p; int nb, max; const char *prefixe; } Liste;

static int plus_petit8(char c) { return tolower((unsigned char)c); }

static void ajouter(Liste *l, const char *nom, int n, const char *detail, int nd, GenreProposition genre) {
    int np = (int)strlen(l->prefixe);
    if (n >= 64 || n < 1 || l->nb >= l->max || (n == np && !strncmp(nom, l->prefixe, (size_t)n))) return;
    if (n < np) return;
    for (int i = 0; i < np; i++) if (plus_petit8(nom[i]) != plus_petit8(l->prefixe[i])) return;
    for (int i = 0; i < l->nb; i++) if ((int)strlen(l->p[i].nom) == n && !strncmp(l->p[i].nom, nom, (size_t)n)) return;
    Proposition *p = &l->p[l->nb++];
    snprintf(p->nom, sizeof(p->nom), "%.*s", n, nom);
    if (nd > 150) for (nd = 150; nd && ((unsigned char)detail[nd] & 0xC0) == 0x80;) nd--;
    snprintf(p->detail, sizeof(p->detail), "%.*s", nd, detail);
    p->genre = genre;
}

/* Fonctions, classes et (avec `variables`) variables d'une source. */
static void parcourir(Liste *l, const char *s, int variables, int membres) {
    const char *commentaire = NULL;
    int n_commentaire = 0;
    while (*s) {
        int n = (int)strcspn(s, "\r\n"), r = 0;
        const char *fin = s + n;
        while (s[r] == ' ') r++;
        const char *p = s + r;
        int fonction = !strncmp(p, "fonction ", 9), classe = !strncmp(p, "classe ", 7);
        if (*p == '#') {
            commentaire = p + 1 + strspn(p + 1, " ");
            n_commentaire = (int)(fin - commentaire);
        } else {
            if ((fonction && (membres < 0 || (membres ? r > 0 : r == 0))) || (classe && membres < 1)) {
                const char *nom = p + (fonction ? 9 : 7);
                nom += strspn(nom, " ");
                int k = 0;
                while (lettre8(nom[k])) k++;
                const char *par = nom + k;
                const char *bout = memchr(par, ')', (size_t)(fin - par));
                char detail[300];
                int np = *par == '(' && bout && bout - par < 120 ? (int)(bout - par) + 1 : 0;
                snprintf(detail, sizeof(detail), "%.*s%s%.*s", np, par, n_commentaire && np ? "  " : "", n_commentaire > 150 ? 150 : n_commentaire, commentaire ? commentaire : "");
                if (!(k && nom[0] == '_')) ajouter(l, nom, k, detail, (int)strlen(detail), classe ? P_CLASSE : P_FONCTION);
                if (fonction && variables && np) {
                    for (const char *q = par + 1; q < bout;) {
                        int m = 0;
                        while (lettre8(q[m])) m++;
                        ajouter(l, q, m, "paramètre", 10, P_VARIABLE);
                        q += m ? m : 1;
                    }
                }
            } else if (variables && !strncmp(p, "soit ", 5)) {
                int k = 0;
                while (lettre8(p[5 + k])) k++;
                ajouter(l, p + 5, k, "variable", 8, P_VARIABLE);
            } else if (variables && !strncmp(p, "pour ", 5)) {
                const char *q = p + 5 + (strncmp(p + 5, "chaque ", 7) ? 0 : 7);
                int k = 0;
                while (lettre8(q[k])) k++;
                ajouter(l, q, k, "variable de boucle", 18, P_VARIABLE);
            }
            commentaire = NULL;
            n_commentaire = 0;
        }
        s = fin;
        if (*s == '\r') s++;
        if (*s == '\n') s++;
    }
}

static char *document8(const Texte *t) {
    int n;
    u16 *s = texte_tout(t, 0, &n);
    char *r = memoire_allouer((size_t)n * 3 + 8);
    en_utf8(s, n, r, n * 3 + 8);
    free(s);
    return r;
}

/* "importe math comme m" : le module derriere un nom, ou NULL. */
static int module_de(const char *doc, const char *nom, char *module, size_t taille) {
    for (const char *p = doc; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        p += strspn(p, " ");
        if (strncmp(p, "importe ", 8)) continue;
        const char *m = p + 8 + strspn(p + 8, " ");
        int n = 0;
        while (lettre8(m[n])) n++;
        const char *a = m + n + strspn(m + n, " "), *alias = m;
        int na = n;
        if (!strncmp(a, "comme ", 6)) {
            alias = a + 6 + strspn(a + 6, " ");
            for (na = 0; lettre8(alias[na]);) na++;
        }
        if (n && (size_t)n < taille && (int)strlen(nom) == na && !strncmp(nom, alias, (size_t)na)) {
            snprintf(module, taille, "%.*s", n, m);
            return 1;
        }
    }
    return 0;
}

static int comparer(const void *a, const void *b) {
    const Proposition *x = a, *y = b;
    static const int rang[] = {2, 1, 0, 3, 1};
    if (rang[x->genre] != rang[y->genre]) return rang[x->genre] - rang[y->genre];
    return strcmp(x->nom, y->nom);
}

int texte_proposer(const Texte *t, const char *modules, LireModule lire, void *donnee, Proposition *p, int max, int *debut) {
    Pos c = t->curseur;
    Ligne *l = &t->lignes[c.l];
    int d = c.c;
    while (d > 0 && est_lettre(l->t[d - 1])) d--;
    *debut = d;
    if (hors_code(t, c) || (d < c.c && l->t[d] < 128 && isdigit(l->t[d]))) return 0;
    char prefixe[64];
    en_utf8(l->t + d, c.c - d, prefixe, sizeof(prefixe));
    Liste liste = {p, 0, max, prefixe};

    if (d > 0 && l->t[d - 1] == '.') {
        int e = d - 1;
        while (e > 0 && est_lettre(l->t[e - 1])) e--;
        char nom[64], module[64];
        en_utf8(l->t + e, d - 1 - e, nom, sizeof(nom));
        if (!nom[0]) return 0;
        char *doc = document8(t);
        char *source = module_de(doc, nom, module, sizeof(module)) && lire ? lire(module, donnee) : NULL;
        if (source) parcourir(&liste, source, 0, 0);
        else parcourir(&liste, doc, 0, 1); /* objet : les fonctions des classes du document */
        free(source);
        free(doc);
        qsort(p, (size_t)liste.nb, sizeof(*p), comparer);
        return liste.nb;
    }

    int r = 0;
    while (r < d && l->t[r] == ' ') r++;
    if (commence_par(t, c.l, "importe") && d > r + 7) {
        for (const char *m = modules; m && *m;) {
            int n = (int)strcspn(m, " ");
            ajouter(&liste, m, n, "module", 6, P_MODULE);
            m += n;
            m += strspn(m, " ");
        }
        return liste.nb;
    }
    if (commence_par(t, c.l, "fonction") || commence_par(t, c.l, "classe") || (commence_par(t, c.l, "soit") && d == r + 5)) return 0;
    if (!prefixe[0]) return 0;

    /* le mot en cours d'ecriture n'est pas une proposition */
    char *doc = document8(t);
    parcourir(&liste, doc, 1, -1);
    for (const char *q = doc; q; q = strchr(q, '\n') ? strchr(q, '\n') + 1 : NULL) {
        q += strspn(q, " ");
        if (strncmp(q, "importe ", 8)) continue;
        int n = 0;
        while (lettre8(q[8 + n])) n++;
        ajouter(&liste, q + 8, n, "module", 6, P_MODULE);
    }
    free(doc);
    for (int i = 0; i < NB(NATIFS); i++) ajouter(&liste, NATIFS[i].nom, (int)strlen(NATIFS[i].nom), NATIFS[i].detail, (int)strlen(NATIFS[i].detail), P_FONCTION);
    const char *const *listes[2] = {MOTS_CLES, CONSTANTES};
    int tailles[2] = {NB(MOTS_CLES), NB(CONSTANTES)};
    for (int k = 0; k < 2; k++) for (int i = 0; i < tailles[k]; i++) {
        const char *aide = "";
        for (int j = 0; j < NB(AIDE_MOTS); j++) if (!strcmp(AIDE_MOTS[j].nom, listes[k][i])) aide = AIDE_MOTS[j].detail;
        ajouter(&liste, listes[k][i], (int)strlen(listes[k][i]), aide, (int)strlen(aide), P_MOT_CLE);
    }
    qsort(p, (size_t)liste.nb, sizeof(*p), comparer);
    return liste.nb;
}

static int de_utf8(const char *s, u16 *d, int max) {
    int k = 0;
    while (*s && k + 2 < max) {
        unsigned char c = (unsigned char)*s++;
        uint32_t v = c;
        int suite = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (suite) v = c & (0x3F >> suite);
        while (suite-- && *s) v = v << 6 | (*s++ & 0x3F);
        if (v >= 0x10000) { d[k++] = (u16)(0xD800 + ((v - 0x10000) >> 10)); d[k++] = (u16)(0xDC00 + ((v - 0x10000) & 0x3FF)); }
        else d[k++] = (u16)v;
    }
    return k;
}

void texte_accepter(Texte *t, const Proposition *p, int debut) {
    u16 s[80];
    int n = de_utf8(p->nom, s, 70);
    Pos a = {t->curseur.l, debut}, b = t->curseur;
    while (est_lettre(car(t, b))) b.c++;
    int fonction = p->genre == P_FONCTION && car(t, b) != '(', sans = !strncmp(p->detail, "()", 2);
    if (fonction) { s[n++] = '('; s[n++] = ')'; }
    texte_remplacer(t, a, b, s, n);
    if (fonction && !sans) texte_placer(t, (Pos){t->curseur.l, t->curseur.c - 1}, 0);
}

int texte_signature(const Texte *t, LireModule lire, void *donnee, Proposition *p, int *argument) {
    Pos c = t->curseur;
    Ligne *l = &t->lignes[c.l];
    if (!l->n || !c.c) return 0;
    uint8_t *classes = memoire_allouer((size_t)l->n);
    texte_colorer(l->t, l->n, classes);
    int profondeur = 0, i = c.c - 1;
    for (; i >= 0; i--) {
        if (classes[i] == C_TEXTE || classes[i] == C_COMMENTAIRE) continue;
        u16 x = l->t[i];
        if (x == ')' || x == ']' || x == '}') profondeur++;
        else if ((x == '(' || x == '[' || x == '{') && profondeur-- == 0) break;
    }
    int trouve = 0;
    if (i > 0 && l->t[i] == '(' && est_lettre(l->t[i - 1])) {
        int d = i;
        while (d > 0 && est_lettre(l->t[d - 1])) d--;
        char nom[64], objet[64] = "", module[64];
        en_utf8(l->t + d, i - d, nom, sizeof(nom));
        if (d > 0 && l->t[d - 1] == '.') {
            int e = d - 1;
            while (e > 0 && est_lettre(l->t[e - 1])) e--;
            en_utf8(l->t + e, d - 1 - e, objet, sizeof(objet));
        }
        Proposition *tous = memoire_allouer(400 * sizeof(Proposition));
        Liste liste = {tous, 0, 400, ""};
        char *doc = document8(t);
        char *source = objet[0] && module_de(doc, objet, module, sizeof(module)) && lire ? lire(module, donnee) : NULL;
        if (source) parcourir(&liste, source, 0, 0);
        else {
            parcourir(&liste, doc, 0, -1);
            if (!objet[0]) for (int k = 0; k < NB(NATIFS); k++) ajouter(&liste, NATIFS[k].nom, (int)strlen(NATIFS[k].nom), NATIFS[k].detail, (int)strlen(NATIFS[k].detail), P_FONCTION);
        }
        for (int k = 0; k < liste.nb && !trouve; k++) {
            if (tous[k].genre != P_FONCTION || strcmp(tous[k].nom, nom)) continue;
            *p = tous[k];
            trouve = 1;
        }
        free(source);
        free(doc);
        free(tous);
        /* arguments separes par des virgules ou des espaces */
        *argument = 0;
        int dans = 0;
        profondeur = 0;
        for (int k = i + 1; k < c.c; k++) {
            u16 x = l->t[k];
            int texte = classes[k] == C_TEXTE;
            if (!texte && (x == '(' || x == '[' || x == '{')) profondeur++;
            if (!texte && (x == ')' || x == ']' || x == '}')) profondeur--;
            int separe = !texte && profondeur == 0 && (x == ',' || x == ' ');
            if (separe && dans) { ++*argument; dans = 0; }
            else if (!separe) dans = 1;
        }
    }
    free(classes);
    return trouve;
}

int texte_plan(const Texte *t, Repere *r, int max) {
    int nb = 0;
    for (int l = 0; l < t->nb && nb < max; l++) {
        int classe = commence_par(t, l, "classe");
        if (!classe && !commence_par(t, l, "fonction")) continue;
        int d = retrait_de(t, l), a = d + (classe ? 6 : 8);
        while (car(t, (Pos){l, a}) == ' ') a++;
        int b = a;
        while (est_lettre(car(t, (Pos){l, b}))) b++;
        if (b == a) continue;
        en_utf8(t->lignes[l].t + a, b - a, r[nb].nom, sizeof(r[nb].nom));
        r[nb].ligne = l;
        r[nb].niveau = d / RETRAIT;
        r[nb++].classe = classe;
    }
    return nb;
}
