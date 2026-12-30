#include "paquet.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "analyseur.h"
#include "erreur.h"
#include "interpreteur.h"
#include "lexer.h"
#include "memoire.h"
#include "util.h"

/* A la fin du fichier : entrees, puis nombre d'entrees, options et taille des
   entrees sur 4 octets chacun, puis la signature. */
#define SIGNATURE "ELGPAQ01"
#define TAILLE_FIN 20
#define PAQUET_MAX ((uint32_t)256 << 20)

typedef struct { char *cle, *contenu; uint32_t taille; } Entree;

static Entree *g_entrees = NULL;
static uint32_t g_nb_entrees = 0;
static int g_options = 0, g_actif = 0;

static uint32_t lire32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void ecrire32(FILE *f, uint32_t v) {
    unsigned char p[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    fwrite(p, 1, 4, f);
}

static void ajouter(char *cle, char *contenu, uint32_t taille) {
    g_entrees = memoire_reallouer(g_entrees, sizeof(Entree) * (g_nb_entrees + 1));
    g_entrees[g_nb_entrees++] = (Entree){cle, contenu, taille};
}

/* Champ precede de sa taille ; NULL s'il deborde. */
static char *champ(const unsigned char **p, uint32_t *reste, uint32_t *taille) {
    if (*reste < 4) return NULL;
    uint32_t n = lire32(*p);
    if (n > *reste - 4) return NULL;
    char *s = memoire_allouer((size_t)n + 1);
    memcpy(s, *p + 4, n);
    s[n] = '\0';
    *p += 4 + (size_t)n;
    *reste -= 4 + n;
    if (taille) *taille = n;
    return s;
}

int paquet_charger(void) {
    char chemin[4096];
    if (!obtenir_executable(chemin, sizeof(chemin))) return 0;
    FILE *f = ouvrir_fichier(chemin, "rb");
    if (!f) return 0;
    unsigned char fin[TAILLE_FIN];
    if (fseek(f, -TAILLE_FIN, SEEK_END) != 0 || fread(fin, 1, TAILLE_FIN, f) != TAILLE_FIN ||
        memcmp(fin + 12, SIGNATURE, 8) != 0) {
        fclose(f);
        return 0;
    }
    uint32_t nb = lire32(fin), taille = lire32(fin + 8);
    unsigned char *donnees = NULL;
    int complet = taille <= PAQUET_MAX && fseek(f, -(long)taille - TAILLE_FIN, SEEK_END) == 0;
    if (complet) {
        donnees = memoire_allouer(taille);
        complet = fread(donnees, 1, taille, f) == taille;
    }
    fclose(f);
    const unsigned char *p = donnees;
    uint32_t reste = taille;
    for (uint32_t i = 0; complet && i < nb; i++) {
        uint32_t n = 0;
        char *cle = champ(&p, &reste, NULL);
        char *contenu = cle ? champ(&p, &reste, &n) : NULL;
        if (!contenu) { free(cle); complet = 0; break; }
        ajouter(cle, contenu, n);
    }
    free(donnees);
    if (!complet || g_nb_entrees == 0 || strncmp(g_entrees[0].cle, "./", 2) != 0) {
        fprintf(stderr, "Erreur: ce programme est abime, il faut le telecharger ou le construire a nouveau\n");
        exit(1);
    }
    g_options = (int)lire32(fin + 4);
    g_actif = 1;
    return 1;
}

int paquet_actif(void) { return g_actif; }
int paquet_protege(void) { return g_options & 1; }
const char *paquet_nom(void) { return g_entrees[0].cle; }

static Entree *chercher(const char *cle) {
    for (uint32_t i = 0; i < g_nb_entrees; i++) {
        if (strcmp(g_entrees[i].cle, cle) == 0) return &g_entrees[i];
    }
    return NULL;
}

char *paquet_lire(const char *cle) {
    Entree *e = chercher(cle);
    return e ? memoire_dupliquer(e->contenu) : NULL;
}

/* Range un script puis, de proche en proche, tout ce qu'il importe. */
static void rassembler(const char *cle, const char *chemin, int systeme) {
    if (chercher(cle)) return;
    char *source = lire_fichier(chemin);
    ajouter(memoire_dupliquer(cle), source, (uint32_t)strlen(source));
    Source *precedente = g_source;
    g_source = source_creer(chemin, source, systeme);
    ListeJetons l = lexer_tokeniser(source);
    analyseur_analyser(l);
    char dossier_cle[4096], dossier[4096], sous_cle[4096], sous_chemin[4096];
    obtenir_dossier(dossier_cle, sizeof(dossier_cle), cle);
    obtenir_dossier(dossier, sizeof(dossier), chemin);
    for (int i = 0; i + 1 < l.compte; i++) {
        if (l.jetons[i].type != T_IMPORTE) continue;
        const Jeton *j = &l.jetons[i + 1];
        interpreteur_chemin_module(sous_chemin, sizeof(sous_chemin), dossier, j->texte, j->type == T_IDENT, j->ligne);
        if (j->type == T_IDENT) snprintf(sous_cle, sizeof(sous_cle), PAQUET_SYSTEME "%s", j->texte);
        else interpreteur_chemin_module(sous_cle, sizeof(sous_cle), dossier_cle, j->texte, 0, j->ligne);
        FILE *f = ouvrir_fichier(sous_chemin, "rb");
        if (!f) erreur_levee_f(j->ligne, "impossible d'importer '%.300s'", j->texte);
        fclose(f);
        rassembler(sous_cle, sous_chemin, j->type == T_IDENT);
    }
    g_source = precedente;
}

static _Noreturn void abandonner(const char *raison, const char *chemin) {
    fprintf(stderr, "Erreur: %s '%s'\n", raison, chemin);
    exit(1);
}

void paquet_construire(const char *script, const char *sortie, int protege) {
    char programme[4096], dossier[4096], provisoire[4200];
    const char *nom = script;
    for (const char *p = script; *p; p++) if (*p == '/' || *p == '\\') nom = p + 1;
    char cle[4096];
    snprintf(cle, sizeof(cle), "./%.4000s", nom);
    rassembler(cle, script, 0);

    if (!obtenir_executable(programme, sizeof(programme))) abandonner("interpreteur introuvable", ".");
    FILE *entree = ouvrir_fichier(programme, "rb");
    if (!entree) abandonner("impossible de lire", programme);
    obtenir_dossier(dossier, sizeof(dossier), sortie);
    snprintf(provisoire, sizeof(provisoire), "%.4000s.tmp", sortie);
    FILE *f = ouvrir_fichier(provisoire, "wb");
    if (!f) abandonner("impossible d'ecrire", sortie);

    static char tampon[1 << 16];
    size_t lu;
    while ((lu = fread(tampon, 1, sizeof(tampon), entree)) > 0) fwrite(tampon, 1, lu, f);
    int echec = ferror(entree);
    fclose(entree);
    uint64_t taille = 0;
    for (uint32_t i = 0; i < g_nb_entrees; i++) {
        uint32_t n = (uint32_t)strlen(g_entrees[i].cle);
        ecrire32(f, n);
        fwrite(g_entrees[i].cle, 1, n, f);
        ecrire32(f, g_entrees[i].taille);
        fwrite(g_entrees[i].contenu, 1, g_entrees[i].taille, f);
        taille += 8 + (uint64_t)n + g_entrees[i].taille;
    }
    if (taille > PAQUET_MAX) echec = 1;
    ecrire32(f, g_nb_entrees);
    ecrire32(f, protege ? 1 : 0);
    ecrire32(f, (uint32_t)taille);
    fwrite(SIGNATURE, 1, 8, f);
    echec |= ferror(f);
    echec |= fclose(f) != 0;
#ifndef _WIN32
    if (!echec) echec = chmod(provisoire, 0755) != 0;
#endif
    if (echec || !deplacer_fichier(provisoire, sortie)) {
        supprimer_fichier(provisoire);
        abandonner("impossible d'ecrire", sortie);
    }
    printf("Programme cree : %s (%u fichier%s)\n", sortie, (unsigned)g_nb_entrees, g_nb_entrees > 1 ? "s" : "");
}
