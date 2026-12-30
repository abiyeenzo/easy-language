#include "natifs_dessin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ecran.h"
#include "interpreteur.h"
#include "memoire.h"
#include "png.h"
#include "utf8.h"
#include "util.h"

#define IMAGES_MAX 256
#define PIXELS_MAX (32 * 1024 * 1024)
#define FICHIER_MAX (64 * 1024 * 1024)

typedef struct { uint32_t *pixels; int largeur, hauteur; } Image;

static Image g_toile;
static Image g_images[IMAGES_MAX];
static int g_nb_images;
static size_t g_pixels_images;

/* ------------------------------------------------------------------ */
/* arguments                                                          */

static double nombre(Valeur v, int ligne) {
    if (!valeur_est_nombre(v)) interpreteur_erreur(ligne, "dessin : une position ou une taille doit etre un nombre");
    double d = valeur_comme_reel(v);
    if (!(d > -1e6)) return -1e6;
    return d < 1e6 ? d : 1e6;
}

static const char *exiger_texte(Valeur v, int ligne, const char *msg) {
    if (v.type != V_TEXTE) interpreteur_erreur(ligne, msg);
    return v.comme.texte;
}

static uint32_t couleur(Valeur v, int ligne) {
    static const struct { const char *nom; uint32_t c; } noms[] = {
        {"noir", 0x000000}, {"blanc", 0xFFFFFF}, {"gris", 0x808080}, {"rouge", 0xE53935}, {"vert", 0x43A047},
        {"bleu", 0x1E66F5}, {"jaune", 0xFFD600}, {"orange", 0xFB8C00}, {"violet", 0x8E24AA}, {"rose", 0xF06292},
        {"marron", 0x795548}, {"cyan", 0x00BCD4},
    };
    const char *s = exiger_texte(v, ligne, "dessin : une couleur s'ecrit \"rouge\" ou \"#FF8800\"");
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) if (!strcmp(s, noms[i].nom)) return noms[i].c;
    if (s[0] == '#' && strlen(s) == 7 && strspn(s + 1, "0123456789abcdefABCDEF") == 6) return (uint32_t)strtoul(s + 1, NULL, 16);
    interpreteur_erreur(ligne, "dessin : couleur inconnue. Couleurs : noir, blanc, gris, rouge, vert, bleu, jaune, orange, violet, rose, marron, cyan, ou \"#FF8800\"");
    return 0;
}

static Image *image_de(Valeur v, int ligne) {
    if (v.type != V_ENTIER || v.comme.entier < 1 || v.comme.entier > g_nb_images) {
        interpreteur_erreur(ligne, "dessin : cette image n'existe pas, la charger avec dessin.charger_image");
    }
    return &g_images[v.comme.entier - 1];
}

/* ------------------------------------------------------------------ */
/* trace                                                              */

static int borne(double v, int max) { return v < 0 ? 0 : v > max ? max : (int)v; }

static void remplir(int y, int x1, int x2, uint32_t c) {
    uint32_t *l = g_toile.pixels + (size_t)y * (size_t)g_toile.largeur;
    for (int x = x1; x < x2; x++) l[x] = c;
}

static void rectangle(double x, double y, double l, double h, uint32_t c) {
    int x1 = borne(round(x), g_toile.largeur), x2 = borne(round(x + l), g_toile.largeur);
    int y2 = borne(round(y + h), g_toile.hauteur);
    for (int j = borne(round(y), g_toile.hauteur); j < y2; j++) remplir(j, x1, x2, c);
}

static void cercle(double x, double y, double r, uint32_t c) {
    if (r <= 0) return;
    int fin = borne(ceil(y + r), g_toile.hauteur);
    for (int j = borne(floor(y - r), g_toile.hauteur); j < fin; j++) {
        double dy = j + 0.5 - y, d = r * r - dy * dy;
        if (d <= 0) continue;
        d = sqrt(d);
        remplir(j, borne(round(x - d), g_toile.largeur), borne(round(x + d), g_toile.largeur), c);
    }
}

static void ligne_epaisse(double x1, double y1, double x2, double y2, double e, uint32_t c) {
    double r = (e < 1 ? 1 : e) / 2, dx = x2 - x1, dy = y2 - y1, n = dx * dx + dy * dy;
    int xf = borne(ceil(fmax(x1, x2) + r), g_toile.largeur), yf = borne(ceil(fmax(y1, y2) + r), g_toile.hauteur);
    int xd = borne(floor(fmin(x1, x2) - r), g_toile.largeur);
    for (int j = borne(floor(fmin(y1, y2) - r), g_toile.hauteur); j < yf; j++) {
        uint32_t *l = g_toile.pixels + (size_t)j * (size_t)g_toile.largeur;
        for (int i = xd; i < xf; i++) {
            double px = i + 0.5 - x1, py = j + 0.5 - y1;
            double t = n > 0 ? (px * dx + py * dy) / n : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            px -= t * dx;
            py -= t * dy;
            if (px * px + py * py <= r * r) l[i] = c;
        }
    }
}

static void image(const Image *im, double x, double y, double l, double h) {
    x = round(x); y = round(y); l = round(l); h = round(h);
    if (l < 1 || h < 1) return;
    int xf = borne(x + l, g_toile.largeur), yf = borne(y + h, g_toile.hauteur);
    for (int j = borne(y, g_toile.hauteur); j < yf; j++) {
        const uint32_t *source = im->pixels + (size_t)((j - y) * im->hauteur / h) * (size_t)im->largeur;
        uint32_t *dest = g_toile.pixels + (size_t)j * (size_t)g_toile.largeur;
        for (int i = borne(x, g_toile.largeur); i < xf; i++) {
            uint32_t s = source[(size_t)((i - x) * im->largeur / l)], a = s >> 24, d = dest[i];
            if (a == 255) { dest[i] = s & 0xFFFFFF; continue; }
            uint32_t rb = ((s & 0xFF00FF) * a + (d & 0xFF00FF) * (255 - a)) >> 8 & 0xFF00FF;
            uint32_t v = ((s & 0x00FF00) * a + (d & 0x00FF00) * (255 - a)) >> 8 & 0x00FF00;
            dest[i] = rb | v;
        }
    }
}

/* ------------------------------------------------------------------ */
/* texte : caracteres de 5 colonnes, bit 0 en haut, dans une case de   */
/* 6 sur 12 (3 rangees pour les accents des majuscules).               */

static const uint8_t POLICE[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x56,0x20,0x50}, {0x00,0x08,0x07,0x03,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x2A,0x1C,0x7F,0x1C,0x2A}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x80,0x70,0x30,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x00,0x60,0x60,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x72,0x49,0x49,0x49,0x46}, {0x21,0x41,0x49,0x4D,0x33},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x31}, {0x41,0x21,0x11,0x09,0x07},
    {0x36,0x49,0x49,0x49,0x36}, {0x46,0x49,0x49,0x29,0x1E}, {0x00,0x00,0x14,0x00,0x00}, {0x00,0x40,0x34,0x00,0x00},
    {0x00,0x08,0x14,0x22,0x41}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x59,0x09,0x06},
    {0x3E,0x41,0x5D,0x59,0x4E}, {0x7C,0x12,0x11,0x12,0x7C}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x41,0x3E}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x41,0x51,0x73},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x1C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x26,0x49,0x49,0x49,0x32},
    {0x03,0x01,0x7F,0x01,0x03}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x03,0x04,0x78,0x04,0x03}, {0x61,0x59,0x49,0x4D,0x43}, {0x00,0x7F,0x41,0x41,0x41},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x41,0x7F}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},
    {0x00,0x03,0x07,0x08,0x00}, {0x20,0x54,0x54,0x78,0x40}, {0x7F,0x28,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x28},
    {0x38,0x44,0x44,0x28,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x00,0x08,0x7E,0x09,0x02}, {0x18,0xA4,0xA4,0x9C,0x78},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x40,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x78,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},
    {0xFC,0x18,0x24,0x24,0x18}, {0x18,0x24,0x24,0x18,0xFC}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x24},
    {0x04,0x04,0x3F,0x44,0x24}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44}, {0x4C,0x90,0x90,0x90,0x7C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x77,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x02,0x01,0x02,0x04,0x02}
};

/* Rangees de la case (12 bits par colonne) pour un caractere Unicode. */
static void glyphe(int32_t code, uint16_t colonnes[5]) {
    static const struct { int32_t code; char base, accent; } accentues[] = {
        {0xC0,'A','`'},{0xC2,'A','^'},{0xC4,'A',':'},{0xC7,'C',','},{0xC8,'E','`'},{0xC9,'E','\''},{0xCA,'E','^'},{0xCB,'E',':'},
        {0xCE,'I','^'},{0xCF,'I',':'},{0xD4,'O','^'},{0xD6,'O',':'},{0xD9,'U','`'},{0xDB,'U','^'},{0xDC,'U',':'},
        {0xE0,'a','`'},{0xE1,'a','\''},{0xE2,'a','^'},{0xE4,'a',':'},{0xE7,'c',','},{0xE8,'e','`'},{0xE9,'e','\''},{0xEA,'e','^'},
        {0xEB,'e',':'},{0xED,'i','\''},{0xEE,'i','^'},{0xEF,'i',':'},{0xF1,'n','^'},{0xF3,'o','\''},{0xF4,'o','^'},{0xF6,'o',':'},
        {0xF9,'u','`'},{0xFA,'u','\''},{0xFB,'u','^'},{0xFC,'u',':'},{0x2019,'\'',0},
    };
    char base = code >= 32 && code < 127 ? (char)code : '?', accent = 0;
    for (size_t i = 0; i < sizeof(accentues) / sizeof(accentues[0]); i++) {
        if (accentues[i].code == code) { base = accentues[i].base; accent = accentues[i].accent; }
    }
    for (int i = 0; i < 5; i++) colonnes[i] = (uint16_t)(POLICE[base - 32][i] << 3);
    if (!accent) return;
    if (base == 'i') colonnes[2] = 0x7C << 3; /* sans le point */
    if (accent == ',') { colonnes[2] |= 1 << 10; colonnes[3] |= 1 << 11; return; }
    int haut = base >= 'a' ? 3 : 0;
    switch (accent) {
        case '\'': colonnes[2] |= (uint16_t)(2 << haut); colonnes[3] |= (uint16_t)(1 << haut); break;
        case '`': colonnes[1] |= (uint16_t)(1 << haut); colonnes[2] |= (uint16_t)(2 << haut); break;
        case '^': colonnes[1] |= (uint16_t)(2 << haut); colonnes[2] |= (uint16_t)(1 << haut); colonnes[3] |= (uint16_t)(2 << haut); break;
        default: colonnes[1] |= (uint16_t)(1 << haut); colonnes[3] |= (uint16_t)(1 << haut); break;
    }
}

static void ecrire(double x0, double y0, Valeur v, double taille, uint32_t c) {
    Texte *t = texte_entete(v.comme.texte);
    if (taille < 1) return;
    double x = round(x0), y = round(y0), large = taille / 2;
    for (size_t p = 0; p < t->octets;) {
        int32_t code;
        p += (size_t)utf8_lire(t->donnees + p, t->octets - p, &code);
        if (code == '\n') { x = round(x0); y += round(taille); continue; }
        if (x < g_toile.largeur && x + large > 0 && y < g_toile.hauteur && y + taille > 0) {
            uint16_t colonnes[5];
            glyphe(code, colonnes);
            int xf = borne(x + large, g_toile.largeur), yf = borne(y + taille, g_toile.hauteur);
            for (int j = borne(y, g_toile.hauteur); j < yf; j++) {
                int rangee = (int)((j - y) * 12 / taille);
                uint32_t *l = g_toile.pixels + (size_t)j * (size_t)g_toile.largeur;
                for (int i = borne(ceil(x), g_toile.largeur); i < xf; i++) {
                    int colonne = (int)((i - x) * 6 / large);
                    if (colonne < 5 && colonnes[colonne] >> rangee & 1) l[i] = c;
                }
            }
        }
        x += large;
    }
}

/* ------------------------------------------------------------------ */

static void creer_toile(Valeur l, Valeur h, int ligne) {
    if (l.type != V_ENTIER || h.type != V_ENTIER || l.comme.entier < 1 || h.comme.entier < 1 ||
        l.comme.entier > IMAGE_COTE_MAX || h.comme.entier > IMAGE_COTE_MAX) {
        interpreteur_erreur(ligne, "dessin : la largeur et la hauteur sont des entiers de 1 a 4096");
    }
    ecran_fermer();
    free(g_toile.pixels);
    g_toile.pixels = calloc((size_t)l.comme.entier * (size_t)h.comme.entier, sizeof(uint32_t));
    if (!g_toile.pixels) interpreteur_erreur(ligne, "memoire insuffisante");
    g_toile.largeur = (int)l.comme.entier;
    g_toile.hauteur = (int)h.comme.entier;
    memset(&g_ecran, 0, sizeof(g_ecran));
}

static Valeur charger(const char *chemin, int ligne) {
    if (g_nb_images >= IMAGES_MAX) interpreteur_erreur(ligne, "dessin : trop d'images chargees (256 au plus)");
    FILE *f = ouvrir_fichier(chemin, "rb");
    if (!f) interpreteur_erreur(ligne, "dessin : impossible d'ouvrir cette image");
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
        if (capacite > FICHIER_MAX) { erreur = "fichier trop gros (64 Mo au plus)"; break; }
    }
    fclose(f);
    Image im = {0};
    if (!erreur) im.pixels = png_lire(octets, n, &im.largeur, &im.hauteur, &erreur);
    free(octets);
    if (im.pixels && g_pixels_images + (size_t)im.largeur * (size_t)im.hauteur > PIXELS_MAX) {
        free(im.pixels);
        im.pixels = NULL;
        erreur = "trop d'images chargees en memoire";
    }
    if (!im.pixels) {
        char msg[200];
        snprintf(msg, sizeof(msg), "dessin : %s", erreur);
        interpreteur_erreur(ligne, msg);
    }
    g_pixels_images += (size_t)im.largeur * (size_t)im.hauteur;
    g_images[g_nb_images++] = im;
    return valeur_entier(g_nb_images);
}

static int code_de_touche(const char *s) {
    static const char *noms[] = {"", "gauche", "droite", "haut", "bas", "espace", "entree", "echap"};
    for (int i = 1; i <= TOUCHE_ECHAP; i++) if (!strcmp(s, noms[i])) return i;
    if (s[0] && !s[1]) {
        if (s[0] >= 'A' && s[0] <= 'Z') return s[0] - 'A' + 'a';
        if ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9')) return s[0];
    }
    return 0;
}

static Valeur paire(int a, int b) {
    Valeur v = valeur_liste_vide();
    liste_ajoute(v.comme.liste, valeur_entier(a));
    liste_ajoute(v.comme.liste, valeur_entier(b));
    return v;
}

static const struct { const char *nom; int nb_args; } FONCTIONS[] = {
    {"dessin_toile", 2}, {"dessin_ouvrir", 3}, {"dessin_fermer", 0}, {"dessin_montrer", 0}, {"dessin_effacer", 1},
    {"dessin_rectangle", 5}, {"dessin_cercle", 4}, {"dessin_ligne", 6}, {"dessin_texte", 5}, {"dessin_charger", 1},
    {"dessin_image", 5}, {"dessin_taille", 1}, {"dessin_enregistrer", 1}, {"dessin_touche", 1}, {"dessin_souris", 0}, {"dessin_clic", 0},
};

static int numero(const char *nom) {
    for (size_t i = 0; i < sizeof(FONCTIONS) / sizeof(FONCTIONS[0]); i++) if (!strcmp(nom, FONCTIONS[i].nom)) return (int)i;
    return -1;
}

int natifs_dessin_est(const char *nom) { return !strncmp(nom, "dessin_", 7) && numero(nom) >= 0; }

Valeur natifs_dessin_appeler(const char *nom, Valeur *a, int nb_args, int ligne) {
    if (nb_args != FONCTIONS[numero(nom)].nb_args) interpreteur_erreur(ligne, "dessin : nombre d'arguments incorrect");
    nom += 7;
    if (!strcmp(nom, "toile")) { creer_toile(a[0], a[1], ligne); return valeur_rien(); }
    if (!strcmp(nom, "ouvrir")) {
        const char *titre = exiger_texte(a[0], ligne, "dessin : le titre de la fenetre est un texte");
        creer_toile(a[1], a[2], ligne);
        const char *erreur = ecran_ouvrir(titre, g_toile.largeur, g_toile.hauteur);
        if (erreur) {
            char msg[200];
            snprintf(msg, sizeof(msg), "dessin : %s", erreur);
            interpreteur_erreur(ligne, msg);
        }
        return valeur_rien();
    }
    if (!strcmp(nom, "charger")) return charger(exiger_texte(a[0], ligne, "dessin : le nom de l'image est un texte"), ligne);
    if (!strcmp(nom, "taille")) { Image *im = image_de(a[0], ligne); return paire(im->largeur, im->hauteur); }

    if (!g_toile.pixels) interpreteur_erreur(ligne, "dessin : ouvrir d'abord la fenetre avec dessin.ouvrir(\"Titre\" 640 480)");
    if (!strcmp(nom, "fermer")) { ecran_fermer(); return valeur_rien(); }
    if (!strcmp(nom, "montrer")) {
        fflush(stdout);
        memset(g_ecran.frappees, 0, sizeof(g_ecran.frappees));
        g_ecran.clic_bref = 0;
        if (g_ecran.ouvert) ecran_montrer(g_toile.pixels, g_toile.largeur, g_toile.hauteur);
        if (g_ecran.ouvert) ecran_cadencer();
        ecran_evenements();
        return valeur_booleen(g_ecran.ouvert);
    }
    if (!strcmp(nom, "effacer")) {
        rectangle(0, 0, g_toile.largeur, g_toile.hauteur, couleur(a[0], ligne));
    } else if (!strcmp(nom, "rectangle")) {
        rectangle(nombre(a[0], ligne), nombre(a[1], ligne), nombre(a[2], ligne), nombre(a[3], ligne), couleur(a[4], ligne));
    } else if (!strcmp(nom, "cercle")) {
        cercle(nombre(a[0], ligne), nombre(a[1], ligne), nombre(a[2], ligne), couleur(a[3], ligne));
    } else if (!strcmp(nom, "ligne")) {
        ligne_epaisse(nombre(a[0], ligne), nombre(a[1], ligne), nombre(a[2], ligne), nombre(a[3], ligne), nombre(a[4], ligne), couleur(a[5], ligne));
    } else if (!strcmp(nom, "texte")) {
        exiger_texte(a[2], ligne, "dessin : dessin.texte attend un texte, convertir avec texte(...)");
        ecrire(nombre(a[0], ligne), nombre(a[1], ligne), a[2], nombre(a[3], ligne), couleur(a[4], ligne));
    } else if (!strcmp(nom, "image")) {
        image(image_de(a[0], ligne), nombre(a[1], ligne), nombre(a[2], ligne), nombre(a[3], ligne), nombre(a[4], ligne));
    } else if (!strcmp(nom, "enregistrer")) {
        FILE *f = ouvrir_fichier(exiger_texte(a[0], ligne, "dessin : le nom du fichier est un texte"), "wb");
        int ok = f && png_ecrire(f, g_toile.pixels, g_toile.largeur, g_toile.hauteur);
        if (f && fclose(f)) ok = 0;
        if (!ok) interpreteur_erreur(ligne, "dessin : impossible d'enregistrer l'image");
    } else if (!strcmp(nom, "touche")) {
        int c = code_de_touche(exiger_texte(a[0], ligne, "dessin : une touche s'ecrit \"gauche\" ou \"a\""));
        if (!c) interpreteur_erreur(ligne, "dessin : touche inconnue. Touches : gauche, droite, haut, bas, espace, entree, echap, une lettre ou un chiffre");
        return valeur_booleen(g_ecran.enfoncees[c] || g_ecran.frappees[c]);
    } else if (!strcmp(nom, "souris")) {
        return paire(g_ecran.souris_x, g_ecran.souris_y);
    } else if (!strcmp(nom, "clic")) {
        return valeur_booleen(g_ecran.clic || g_ecran.clic_bref);
    }
    return valeur_rien();
}
