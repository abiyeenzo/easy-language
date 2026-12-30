#include "png.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* decompression (RFC 1950 et 1951)                                   */

typedef struct {
    const uint8_t *entree;
    size_t taille, position;
    uint32_t tampon;
    int nb_bits;
    uint8_t *sortie;
    size_t ecrits, capacite;
    int erreur;
} Flux;

typedef struct { uint16_t comptes[16], symboles[288]; } Huffman;

static int lire_bits(Flux *f, int n) {
    while (f->nb_bits < n) {
        if (f->position >= f->taille) { f->erreur = 1; return 0; }
        f->tampon |= (uint32_t)f->entree[f->position++] << f->nb_bits;
        f->nb_bits += 8;
    }
    int v = (int)(f->tampon & ((1u << n) - 1));
    f->tampon >>= n;
    f->nb_bits -= n;
    return v;
}

/* Renvoie 0 si les longueurs decrivent trop de codes. */
static int huffman_construire(Huffman *h, const uint8_t *longueurs, int n) {
    uint16_t debuts[16];
    memset(h->comptes, 0, sizeof(h->comptes));
    for (int i = 0; i < n; i++) h->comptes[longueurs[i]]++;
    h->comptes[0] = 0;
    int reste = 1;
    for (int l = 1; l < 16; l++) {
        reste = reste * 2 - h->comptes[l];
        if (reste < 0) return 0;
    }
    debuts[1] = 0;
    for (int l = 1; l < 15; l++) debuts[l + 1] = (uint16_t)(debuts[l] + h->comptes[l]);
    for (int i = 0; i < n; i++) if (longueurs[i]) h->symboles[debuts[longueurs[i]]++] = (uint16_t)i;
    return 1;
}

static int lire_symbole(Flux *f, const Huffman *h) {
    int code = 0, premier = 0, indice = 0;
    for (int l = 1; l < 16; l++) {
        code |= lire_bits(f, 1);
        if (f->erreur) return -1;
        int n = h->comptes[l];
        if (code - n < premier) return h->symboles[indice + code - premier];
        indice += n;
        premier = (premier + n) << 1;
        code <<= 1;
    }
    f->erreur = 1;
    return -1;
}

static void bloc_compresse(Flux *f, const Huffman *lettres, const Huffman *distances) {
    static const uint16_t base_l[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t plus_l[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t base_d[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t plus_d[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    for (;;) {
        int s = lire_symbole(f, lettres);
        if (f->erreur || s == 256) return;
        if (s < 256) {
            if (f->ecrits >= f->capacite) { f->erreur = 1; return; }
            f->sortie[f->ecrits++] = (uint8_t)s;
            continue;
        }
        s -= 257;
        if (s >= 29) { f->erreur = 1; return; }
        size_t longueur = base_l[s] + (size_t)lire_bits(f, plus_l[s]);
        int d = lire_symbole(f, distances);
        if (f->erreur || d >= 30) { f->erreur = 1; return; }
        size_t distance = base_d[d] + (size_t)lire_bits(f, plus_d[d]);
        if (f->erreur || distance > f->ecrits || longueur > f->capacite - f->ecrits) { f->erreur = 1; return; }
        for (; longueur; longueur--, f->ecrits++) f->sortie[f->ecrits] = f->sortie[f->ecrits - distance];
    }
}

static void bloc_brut(Flux *f) {
    f->tampon = 0;
    f->nb_bits = 0;
    if (f->taille - f->position < 4) { f->erreur = 1; return; }
    const uint8_t *p = f->entree + f->position;
    size_t n = p[0] | (size_t)p[1] << 8, inverse = p[2] | (size_t)p[3] << 8;
    f->position += 4;
    if (n != (~inverse & 0xFFFF) || n > f->taille - f->position || n > f->capacite - f->ecrits) { f->erreur = 1; return; }
    memcpy(f->sortie + f->ecrits, f->entree + f->position, n);
    f->position += n;
    f->ecrits += n;
}

static void bloc_dynamique(Flux *f, Huffman *lettres, Huffman *distances) {
    static const uint8_t ordre[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    uint8_t longueurs[320] = {0};
    int nl = lire_bits(f, 5) + 257, nd = lire_bits(f, 5) + 1, nc = lire_bits(f, 4) + 4;
    if (f->erreur || nl > 286 || nd > 30) { f->erreur = 1; return; }
    for (int i = 0; i < nc; i++) longueurs[ordre[i]] = (uint8_t)lire_bits(f, 3);
    if (f->erreur || !huffman_construire(lettres, longueurs, 19)) { f->erreur = 1; return; }
    memset(longueurs, 0, sizeof(longueurs));
    for (int i = 0; i < nl + nd;) {
        int s = lire_symbole(f, lettres);
        if (f->erreur) return;
        if (s < 16) { longueurs[i++] = (uint8_t)s; continue; }
        uint8_t valeur = 0;
        int fois;
        if (s == 16) {
            if (i == 0) { f->erreur = 1; return; }
            valeur = longueurs[i - 1];
            fois = 3 + lire_bits(f, 2);
        } else {
            fois = s == 17 ? 3 + lire_bits(f, 3) : 11 + lire_bits(f, 7);
        }
        if (f->erreur || fois > nl + nd - i) { f->erreur = 1; return; }
        while (fois--) longueurs[i++] = valeur;
    }
    if (!huffman_construire(lettres, longueurs, nl) || !huffman_construire(distances, longueurs + nl, nd)) f->erreur = 1;
}

static int decompresser(const uint8_t *entree, size_t taille, uint8_t *sortie, size_t attendu) {
    if (taille < 6 || (entree[0] & 15) != 8 || (entree[0] * 256 + entree[1]) % 31 || (entree[1] & 32)) return 0;
    Flux f = {entree, taille, 2, 0, 0, sortie, 0, attendu, 0};
    Huffman lettres, distances;
    int dernier = 0;
    while (!dernier && !f.erreur) {
        dernier = lire_bits(&f, 1);
        int type = lire_bits(&f, 2);
        if (f.erreur) break;
        if (type == 0) { bloc_brut(&f); continue; }
        if (type == 1) {
            uint8_t l[288];
            for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            huffman_construire(&lettres, l, 288);
            memset(l, 5, 30);
            huffman_construire(&distances, l, 30);
        } else if (type == 2) {
            bloc_dynamique(&f, &lettres, &distances);
        } else {
            f.erreur = 1;
        }
        if (!f.erreur) bloc_compresse(&f, &lettres, &distances);
    }
    return !f.erreur && f.ecrits == attendu;
}

/* ------------------------------------------------------------------ */
/* lecture                                                            */

static uint32_t entier32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

static int defiltrer(uint8_t *lignes, size_t pas, int hauteur, int canaux) {
    uint8_t *avant = NULL;
    for (int y = 0; y < hauteur; y++, lignes += pas + 1) {
        uint8_t *l = lignes + 1;
        if (lignes[0] > 4) return 0;
        for (size_t x = 0; x < pas; x++) {
            int a = x >= (size_t)canaux ? l[x - (size_t)canaux] : 0;
            int b = avant ? avant[x] : 0;
            int c = avant && x >= (size_t)canaux ? avant[x - (size_t)canaux] : 0;
            switch (lignes[0]) {
                case 1: l[x] = (uint8_t)(l[x] + a); break;
                case 2: l[x] = (uint8_t)(l[x] + b); break;
                case 3: l[x] = (uint8_t)(l[x] + (a + b) / 2); break;
                case 4: l[x] = (uint8_t)(l[x] + paeth(a, b, c)); break;
                default: break;
            }
        }
        avant = l;
    }
    return 1;
}

uint32_t *png_lire(const uint8_t *o, size_t taille, int *largeur, int *hauteur, const char **erreur) {
    static const uint8_t signature[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    static const int canaux_par_type[7] = {1, 0, 3, 1, 2, 0, 4};
    *erreur = "ce n'est pas une image PNG";
    if (taille < 33 || memcmp(o, signature, 8) || entier32(o + 8) != 13 || memcmp(o + 12, "IHDR", 4)) return NULL;
    uint32_t w = entier32(o + 16), h = entier32(o + 20);
    int type = o[25];
    *erreur = "image trop grande (4096 x 4096 au plus)";
    if (w == 0 || h == 0 || w > IMAGE_COTE_MAX || h > IMAGE_COTE_MAX) return NULL;
    *erreur = "sorte de PNG non prise en charge : l'enregistrer en PNG 8 bits, non entrelace";
    if (o[24] != 8 || type > 6 || !canaux_par_type[type] || o[28] != 0) return NULL;

    *erreur = "image PNG abimee";
    uint32_t palette[256];
    int nb_palette = 0;
    uint8_t *donnees = malloc(taille);
    if (!donnees) return NULL;
    size_t nb = 0;
    for (size_t p = 33; taille - p >= 12;) {
        size_t n = entier32(o + p);
        const uint8_t *nom = o + p + 4, *corps = o + p + 8;
        if (n > taille - p - 12) break;
        if (!memcmp(nom, "IDAT", 4)) { memcpy(donnees + nb, corps, n); nb += n; }
        else if (!memcmp(nom, "PLTE", 4) && n <= 768) {
            nb_palette = (int)(n / 3);
            for (int i = 0; i < nb_palette; i++) palette[i] = 0xFF000000u | (uint32_t)corps[i * 3] << 16 | (uint32_t)corps[i * 3 + 1] << 8 | corps[i * 3 + 2];
        } else if (!memcmp(nom, "tRNS", 4) && type == 3) {
            for (size_t i = 0; i < n && i < (size_t)nb_palette; i++) palette[i] = (palette[i] & 0xFFFFFF) | (uint32_t)corps[i] << 24;
        } else if (!memcmp(nom, "IEND", 4)) break;
        p += n + 12;
    }

    int canaux = canaux_par_type[type];
    size_t pas = (size_t)w * (size_t)canaux, total = (pas + 1) * h;
    uint8_t *lignes = malloc(total);
    uint32_t *pixels = malloc((size_t)w * h * sizeof(uint32_t));
    int valide = lignes && pixels && decompresser(donnees, nb, lignes, total) && defiltrer(lignes, pas, (int)h, canaux);
    for (size_t y = 0; valide && y < h; y++) {
        const uint8_t *s = lignes + y * (pas + 1) + 1;
        for (size_t x = 0; x < w; x++, s += canaux) {
            uint32_t c;
            if (type == 3) {
                if (s[0] >= nb_palette) { valide = 0; break; }
                c = palette[s[0]];
            } else if (type == 0 || type == 4) {
                c = (uint32_t)(type == 4 ? s[1] : 255) << 24 | (uint32_t)s[0] * 0x010101u;
            } else {
                c = (uint32_t)(type == 6 ? s[3] : 255) << 24 | (uint32_t)s[0] << 16 | (uint32_t)s[1] << 8 | s[2];
            }
            pixels[y * w + x] = c;
        }
    }
    free(donnees);
    free(lignes);
    if (!valide) { free(pixels); return NULL; }
    *largeur = (int)w;
    *hauteur = (int)h;
    return pixels;
}

/* ------------------------------------------------------------------ */
/* ecriture, sans compression                                         */

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) {
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
    }
    return c;
}

static void poser32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void morceau(FILE *f, const char *nom, const uint8_t *corps, size_t n) {
    uint8_t tete[8], fin[4];
    poser32(tete, (uint32_t)n);
    memcpy(tete + 4, nom, 4);
    poser32(fin, ~crc(crc(0xFFFFFFFFu, tete + 4, 4), corps, n));
    fwrite(tete, 1, 8, f);
    if (n) fwrite(corps, 1, n, f);
    fwrite(fin, 1, 4, f);
}

int png_ecrire(FILE *f, const uint32_t *pixels, int largeur, int hauteur) {
    static const uint8_t signature[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    size_t pas = (size_t)largeur * 3 + 1; /* tient dans un bloc brut */
    size_t total = 2 + (size_t)hauteur * (pas + 5) + 4;
    uint8_t *z = malloc(total), *p = z, entete[13] = {0};
    if (!z) return 0;
    uint32_t a = 1, b = 0;
    *p++ = 0x78;
    *p++ = 0x01;
    for (int y = 0; y < hauteur; y++) {
        *p++ = y == hauteur - 1;
        *p++ = (uint8_t)pas; *p++ = (uint8_t)(pas >> 8);
        *p++ = (uint8_t)~pas; *p++ = (uint8_t)(~pas >> 8);
        uint8_t *ligne = p;
        *p++ = 0;
        for (int x = 0; x < largeur; x++) {
            uint32_t c = *pixels++;
            *p++ = (uint8_t)(c >> 16); *p++ = (uint8_t)(c >> 8); *p++ = (uint8_t)c;
        }
        for (; ligne < p; ligne++) { a = (a + *ligne) % 65521; b = (b + a) % 65521; }
    }
    poser32(p, b << 16 | a);
    poser32(entete, (uint32_t)largeur);
    poser32(entete + 4, (uint32_t)hauteur);
    entete[8] = 8;
    entete[9] = 2;
    fwrite(signature, 1, 8, f);
    morceau(f, "IHDR", entete, 13);
    morceau(f, "IDAT", z, total);
    morceau(f, "IEND", NULL, 0);
    free(z);
    return !ferror(f);
}
