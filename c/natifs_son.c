#include "natifs_son.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "erreur.h"
#include "sortie_son.h"
#include "util.h"

#define SONS_MAX 256
#define SECONDES_MAX 600 /* par fichier */
#define ECHANTILLONS_MAX ((size_t)128 << 20) /* pour tous les fichiers charges */
#define FICHIER_MAX ((size_t)256 << 20)

typedef struct { int16_t *echantillons; size_t nb; } Son;

static Son g_sons[SONS_MAX];
static int g_nb_sons;
static size_t g_total;

/* ------------------------------------------------------------------ */
/* notes et effets                                                    */

/* "do", "fa#", "si b", "la4" : le la de l'octave 3 est a 440 Hz, comme en
   France. Renvoie -1 si le nom est inconnu. */
static double frequence_de(const char *s) {
    static const struct { const char *nom; int demi_tons; } noms[] = {
        {"do", -9}, {"ré", -7}, {"re", -7}, {"mi", -5}, {"fa", -4}, {"sol", -2}, {"la", 0}, {"si", 2},
    };
    if (!strcmp(s, "silence")) return 0;
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) {
        size_t n = strlen(noms[i].nom);
        if (strncmp(s, noms[i].nom, n)) continue;
        const char *p = s + n;
        int demi_tons = noms[i].demi_tons, octave = 3;
        if (*p == '#') { demi_tons++; p++; }
        else if (*p == 'b') { demi_tons--; p++; }
        if (*p >= '0' && *p <= '7') octave = *p++ - '0';
        return *p ? -1 : 440 * pow(2, octave - 3 + demi_tons / 12.0);
    }
    return -1;
}

static const char *const EFFETS[] = {"tir", "explosion", "piece", "saut", "perdu", "gagne", "clic"};
#define NB_EFFETS (int)(sizeof(EFFETS) / sizeof(EFFETS[0]))

static int effet_numero(const char *nom) {
    if (!strcmp(nom, "pièce")) return 2;
    if (!strcmp(nom, "gagné")) return 5;
    for (int i = 0; i < NB_EFFETS; i++) if (!strcmp(nom, EFFETS[i])) return i;
    return -1;
}

static Son fabriquer_effet(int numero) {
    static const double durees[NB_EFFETS] = {0.16, 0.7, 0.35, 0.22, 0.8, 0.8, 0.03};
    static const double montee[4] = {523.25, 659.26, 783.99, 1046.5}, descente[4] = {392, 349.23, 311.13, 261.63};
    Son s = {NULL, (size_t)(durees[numero] * SON_FREQUENCE)};
    s.echantillons = malloc(s.nb * sizeof(int16_t));
    if (!s.echantillons) { s.nb = 0; return s; }
    double phase = 0, filtre = 0;
    uint32_t hasard = 12345;
    for (size_t i = 0; i < s.nb; i++) {
        double t = (double)i / SON_FREQUENCE, u = (double)i / (double)s.nb, f = 0, v;
        int pas = (int)(u * 4);
        switch (numero) {
            case 0: f = 1500 * pow(0.12, u); break;
            case 2: f = t < 0.08 ? 987.77 : 1318.51; break;
            case 3: f = 250 + 500 * u; break;
            case 4: f = descente[pas]; break;
            case 5: f = montee[pas]; break;
            default: f = 1200; break;
        }
        phase += f / SON_FREQUENCE;
        double carre = phase - floor(phase) < 0.5 ? 1 : -1;
        if (numero == 1) {
            hasard = hasard * 1664525u + 1013904223u;
            double bruit = (double)(hasard >> 16) / 32768 - 1;
            filtre += (bruit - filtre) * (0.35 - 0.3 * u);
            v = filtre * 1.6 * pow(1 - u, 2);
        } else {
            double local = numero == 4 || numero == 5 ? u * 4 - pas : u;
            v = carre * 0.35 * (1 - local);
        }
        v = v > 1 ? 1 : v < -1 ? -1 : v;
        s.echantillons[i] = (int16_t)(v * 26000);
    }
    return s;
}

/* ------------------------------------------------------------------ */
/* fichiers WAV                                                       */

static uint32_t petit32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t petit16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

static double echantillon(const uint8_t *p, int octets) {
    if (octets == 1) return (p[0] - 128) / 128.0;
    if (octets == 2) return (int16_t)petit16(p) / 32768.0;
    int32_t v = (int32_t)((uint32_t)p[octets - 3] << 8 | (uint32_t)p[octets - 2] << 16 | (uint32_t)p[octets - 1] << 24);
    return v / 2147483648.0;
}

/* Moyenne des voies : la sortie n'en a qu'une. */
static double trame(const uint8_t *p, int octets, int voies) {
    double somme = 0;
    for (int i = 0; i < voies; i++) somme += echantillon(p + i * octets, octets);
    return somme / voies;
}

static const char *wav_lire(const uint8_t *o, size_t taille, Son *son) {
    if (taille < 12 || memcmp(o, "RIFF", 4) || memcmp(o + 8, "WAVE", 4)) return "ce n'est pas un fichier WAV";
    const uint8_t *donnees = NULL;
    size_t nb_octets = 0;
    uint32_t format = 0, voies = 0, frequence = 0, bits = 0;
    for (size_t p = 12; taille - p >= 8;) {
        size_t n = petit32(o + p + 4), reste = taille - p - 8;
        const uint8_t *corps = o + p + 8;
        if (!memcmp(o + p, "fmt ", 4) && n >= 16 && n <= reste) {
            format = petit16(corps);
            voies = petit16(corps + 2);
            frequence = petit32(corps + 4);
            bits = petit16(corps + 14);
            if (format == 0xFFFE && n >= 26) format = petit16(corps + 24);
        } else if (!memcmp(o + p, "data", 4)) {
            donnees = corps;
            nb_octets = n < reste ? n : reste;
            break;
        }
        if (n >= reste) break;
        p += 8 + n + (n & 1);
        if (p > taille) break;
    }
    if (!voies || !donnees) return "fichier WAV abime";
    if (format != 1 || voies > 2 || (bits != 8 && bits != 16 && bits != 24 && bits != 32) || frequence < 4000 || frequence > 192000) {
        return "sorte de WAV non prise en charge : l'enregistrer en WAV PCM 16 bits";
    }
    int octets = (int)bits / 8;
    size_t pas = (size_t)octets * voies, nb = nb_octets / pas;
    if (nb == 0) return "ce son est vide";
    if (nb / frequence >= SECONDES_MAX) return "son trop long (10 minutes au plus)";
    size_t sortie = (size_t)((uint64_t)nb * SON_FREQUENCE / frequence);
    if (sortie == 0) sortie = 1;
    if (g_total + sortie > ECHANTILLONS_MAX) return "trop de sons charges en memoire";
    int16_t *e = malloc(sortie * sizeof(int16_t));
    if (!e) return "memoire insuffisante";
    for (size_t i = 0; i < sortie; i++) {
        uint64_t position = (uint64_t)i * frequence;
        size_t k = (size_t)(position / SON_FREQUENCE);
        double part = (double)(position % SON_FREQUENCE) / SON_FREQUENCE;
        if (k >= nb) k = nb - 1;
        double a = trame(donnees + k * pas, octets, (int)voies);
        double b = k + 1 < nb ? trame(donnees + (k + 1) * pas, octets, (int)voies) : a;
        e[i] = (int16_t)((a + (b - a) * part) * 32767);
    }
    *son = (Son){e, sortie};
    return NULL;
}

static Valeur charger(const char *chemin, int ligne) {
    if (g_nb_sons >= SONS_MAX) erreur_lever(ligne, "son : trop de sons charges (256 au plus)");
    FILE *f = ouvrir_fichier(chemin, "rb");
    if (!f) erreur_levee_f(ligne, "son : impossible d'ouvrir '%.200s'", chemin);
    size_t n = 0, capacite = 65536;
    uint8_t *octets = NULL;
    const char *erreur = NULL;
    for (;;) {
        uint8_t *plus = realloc(octets, capacite);
        if (!plus) { erreur = "memoire insuffisante"; break; }
        octets = plus;
        n += fread(octets + n, 1, capacite - n, f);
        if (n < capacite) break;
        capacite *= 2;
        if (capacite > FICHIER_MAX) { erreur = "fichier trop gros"; break; }
    }
    fclose(f);
    Son s = {0};
    if (!erreur) erreur = wav_lire(octets, n, &s);
    free(octets);
    if (erreur) erreur_levee_f(ligne, "son : %s", erreur);
    g_total += s.nb;
    g_sons[g_nb_sons++] = s;
    return valeur_entier(g_nb_sons);
}

/* ------------------------------------------------------------------ */

static const struct { const char *nom; int nb_args; } FONCTIONS[] = {
    {"son_note", 2}, {"son_effet", 1}, {"son_charger", 1}, {"son_jouer", 1}, {"son_boucle", 1},
    {"son_attendre", 0}, {"son_arreter", 0}, {"son_volume", 1},
};

static int numero(const char *nom) {
    for (size_t i = 0; i < sizeof(FONCTIONS) / sizeof(FONCTIONS[0]); i++) if (!strcmp(nom, FONCTIONS[i].nom)) return (int)i;
    return -1;
}

int natifs_son_est(const char *nom) { return !strncmp(nom, "son_", 4) && numero(nom) >= 0; }

static const char *exiger_texte(Valeur v, int ligne, const char *msg) {
    if (v.type != V_TEXTE) erreur_lever(ligne, msg);
    return v.comme.texte;
}

static double exiger_nombre(Valeur v, double mini, double maxi, int ligne, const char *msg) {
    double d = valeur_est_nombre(v) ? valeur_comme_reel(v) : -1;
    if (!(d >= mini && d <= maxi)) erreur_lever(ligne, msg);
    return d;
}

void natifs_son_finir(void) { sortie_son_attendre(); }

Valeur natifs_son_appeler(const char *nom, Valeur *a, int nb_args, int ligne) {
    int k = numero(nom);
    if (nb_args != FONCTIONS[k].nb_args) erreur_lever(ligne, "son : nombre d'arguments incorrect");
    switch (k) {
        case 0: {
            double f = a[0].type == V_TEXTE ? frequence_de(a[0].comme.texte)
                     : valeur_est_nombre(a[0]) ? valeur_comme_reel(a[0]) : -1;
            if (!(f == 0 || (f >= 20 && f <= 20000))) {
                erreur_lever(ligne, "son : une note s'ecrit \"do\", \"fa#\", \"sib\", \"la4\", \"silence\" ou un nombre de 20 a 20000");
            }
            double duree = exiger_nombre(a[1], 0, 60, ligne, "son : une note dure de 0 a 60 secondes");
            if (!sortie_son_note(f, (size_t)(duree * SON_FREQUENCE))) erreur_lever(ligne, "son : trop de notes en attente, utiliser son.attendre()");
            break;
        }
        case 1: {
            static Son effets[NB_EFFETS];
            int e = effet_numero(exiger_texte(a[0], ligne, "son : le nom d'un effet est un texte"));
            if (e < 0) erreur_lever(ligne, "son : effet inconnu. Effets : tir, explosion, piece, saut, perdu, gagne, clic");
            if (!effets[e].echantillons) effets[e] = fabriquer_effet(e);
            if (effets[e].echantillons) sortie_son_jouer(effets[e].echantillons, effets[e].nb, 0);
            break;
        }
        case 2: return charger(exiger_texte(a[0], ligne, "son : le nom du fichier est un texte"), ligne);
        case 3: case 4: {
            if (a[0].type != V_ENTIER || a[0].comme.entier < 1 || a[0].comme.entier > g_nb_sons) {
                erreur_lever(ligne, "son : charger d'abord le son avec son.charger(\"fichier.wav\")");
            }
            Son *s = &g_sons[a[0].comme.entier - 1];
            sortie_son_jouer(s->echantillons, s->nb, k == 4);
            break;
        }
        case 5: sortie_son_attendre(); break;
        case 6: sortie_son_arreter(); break;
        case 7: sortie_son_volume(exiger_nombre(a[0], 0, 100, ligne, "son : le volume va de 0 a 100") / 100); break;
    }
    return valeur_rien();
}
