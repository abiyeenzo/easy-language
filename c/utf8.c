#include "utf8.h"

#include <string.h>

int utf8_lire(const char *s, size_t n, int32_t *code) {
    const unsigned char *p = (const unsigned char *)s;
    if (p[0] < 0x80) { *code = p[0]; return 1; }
    int longueur;
    int32_t c, minimum;
    if ((p[0] & 0xE0) == 0xC0) { longueur = 2; c = p[0] & 0x1F; minimum = 0x80; }
    else if ((p[0] & 0xF0) == 0xE0) { longueur = 3; c = p[0] & 0x0F; minimum = 0x800; }
    else if ((p[0] & 0xF8) == 0xF0) { longueur = 4; c = p[0] & 0x07; minimum = 0x10000; }
    else { *code = -1; return 1; }
    if ((size_t)longueur > n) { *code = -1; return 1; }
    for (int i = 1; i < longueur; i++) {
        if ((p[i] & 0xC0) != 0x80) { *code = -1; return 1; }
        c = (c << 6) | (p[i] & 0x3F);
    }
    if (c < minimum || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) { *code = -1; return 1; }
    *code = c;
    return longueur;
}

int utf8_ecrire(int32_t c, char d[4]) {
    if (c < 0x80) { d[0] = (char)c; return 1; }
    if (c < 0x800) { d[0] = (char)(0xC0 | (c >> 6)); d[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000) {
        d[0] = (char)(0xE0 | (c >> 12)); d[1] = (char)(0x80 | ((c >> 6) & 0x3F)); d[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    d[0] = (char)(0xF0 | (c >> 18)); d[1] = (char)(0x80 | ((c >> 12) & 0x3F));
    d[2] = (char)(0x80 | ((c >> 6) & 0x3F)); d[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

size_t utf8_compter(const char *s, size_t n) {
    size_t i = 0, compte;
    uint64_t bloc;
    for (; i + 8 <= n; i += 8) {
        memcpy(&bloc, s + i, 8);
        if (bloc & 0x8080808080808080ull) break;
    }
    compte = i;
    while (i < n) {
        if ((unsigned char)s[i] < 0x80) { i++; compte++; continue; }
        int32_t c;
        i += (size_t)utf8_lire(s + i, n - i, &c);
        compte++;
    }
    return compte;
}

size_t utf8_decalage(const char *s, size_t n, size_t indice) {
    size_t i = 0;
    int32_t c;
    while (indice > 0 && i < n) { i += (size_t)utf8_lire(s + i, n - i, &c); indice--; }
    return i;
}

/* Latin (Latin-1 et etendu A), grec et cyrillique courants. */

int32_t utf8_majuscule(int32_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? c - 32 : c;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
    if (c == 0xFF) return 0x178;
    if ((c >= 0x100 && c <= 0x130) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return (c & 1) ? c - 1 : c;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c : c - 1;
    if (c == 0x3C2) return 0x3A3;
    if (c >= 0x3B1 && c <= 0x3C9) return c - 32;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    return c;
}

int32_t utf8_minuscule(int32_t c) {
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? c + 32 : c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c == 0x178) return 0xFF;
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) return c | 1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c + 1 : c;
    if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    return c;
}

int utf8_est_lettre(int32_t c) {
    if (c < 0xC0 || c == 0xD7 || c == 0xF7) return 0;
    if (c < 0x2000) return 1; /* latin, accents combinants, grec, cyrillique, arabe, ethiopien... */
    if (c < 0x2C00) return 0; /* ponctuation, fleches, symboles */
    if (c >= 0x3000 && c < 0x3040) return 0;
    if (c >= 0xE000 && c < 0xF900) return 0;
    return c < 0xFE00;
}
