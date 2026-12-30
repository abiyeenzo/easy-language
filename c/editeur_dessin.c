/* Editeur : image, polices, formes lissees et themes. */
#include "editeur.h"

#include <math.h>

static const Couleur SOMBRE[T_NB] = {
    [T_FOND] = 0x17111F, [T_BARRE] = 0x120C19, [T_PANNEAU] = 0x1D1627, [T_LIGNE] = 0x221A2E, [T_SELECTION] = 0x44306B,
    [T_SURVOL] = 0x2B2139, [T_TRAIT] = 0x32273F, [T_CARTE] = 0x251C32, [T_TEXTE] = 0xE9E3F2, [T_DISCRET] = 0x9A8EAE,
    [T_ACCENT] = 0xF2A387, [T_SUR_ACCENT] = 0x2B120A, [T_VIOLET] = 0xB98FE0, [T_ERREUR] = 0xFF7B8A, [T_REUSSITE] = 0x8FD6A0,
    [T_TROUVE] = 0x5A4526, [T_PAUSE] = 0x3F3420,
    [T_SYNTAXE + C_NORMAL] = 0xE9E3F2, [T_SYNTAXE + C_MOT_CLE] = 0xC79BFF, [T_SYNTAXE + C_TEXTE] = 0x9FD8A4,
    [T_SYNTAXE + C_NOMBRE] = 0xF2A387, [T_SYNTAXE + C_COMMENTAIRE] = 0x8478A0, [T_SYNTAXE + C_FONCTION] = 0x8CC8FF,
    [T_SYNTAXE + C_CONSTANTE] = 0xF2A387, [T_SYNTAXE + C_MODULE] = 0xE5C07B, [T_SYNTAXE + C_OPERATEUR] = 0xC9BEDA,
};
static const Couleur CLAIR[T_NB] = {
    [T_FOND] = 0xFFFFFF, [T_BARRE] = 0xF1EDF7, [T_PANNEAU] = 0xF8F6FB, [T_LIGNE] = 0xF5F1FA, [T_SELECTION] = 0xDCCEF5,
    [T_SURVOL] = 0xE6DFF0, [T_TRAIT] = 0xDFD8E9, [T_CARTE] = 0xFFFFFF, [T_TEXTE] = 0x2A2235, [T_DISCRET] = 0x6F6483,
    [T_ACCENT] = 0xBF4F2B, [T_SUR_ACCENT] = 0xFFFFFF, [T_VIOLET] = 0x7440B8, [T_ERREUR] = 0xC4283F, [T_REUSSITE] = 0x25753C,
    [T_TROUVE] = 0xFFE3A6, [T_PAUSE] = 0xFFF1CC,
    [T_SYNTAXE + C_NORMAL] = 0x2A2235, [T_SYNTAXE + C_MOT_CLE] = 0x7B34C4, [T_SYNTAXE + C_TEXTE] = 0x25753C,
    [T_SYNTAXE + C_NOMBRE] = 0xB4461A, [T_SYNTAXE + C_COMMENTAIRE] = 0x7A708C, [T_SYNTAXE + C_FONCTION] = 0x1B5FB3,
    [T_SYNTAXE + C_CONSTANTE] = 0xB4461A, [T_SYNTAXE + C_MODULE] = 0x8A6000, [T_SYNTAXE + C_OPERATEUR] = 0x5A4F6B,
};
const Couleur *g_theme = SOMBRE;
static int g_force_ombre;
void dessin_theme(BOOL sombre) { g_force_ombre = sombre ? 90 : 30; g_theme = sombre ? SOMBRE : CLAIR; }

int g_dpi = 96, g_car = 8, g_ligne = 20, g_monte = 2;
int dp(int x) { return MulDiv(x, g_dpi, 96); }
RECT rc(int x, int y, int l, int h) { return (RECT){x, y, x + l, y + h}; }

/* ------------------------------------------------------------------ */
/* polices                                                            */

static HDC g_dc;
static HFONT g_polices[P_NB];
static int g_hauteurs[P_NB];

static int CALLBACK noter_police(const LOGFONTW *f, const TEXTMETRICW *m, DWORD genre, LPARAM p) {
    (void)f; (void)m; (void)genre;
    *(BOOL *)p = TRUE;
    return 0;
}
static const wchar_t *premiere(const wchar_t *a, const wchar_t *b) {
    LOGFONTW f = {.lfCharSet = DEFAULT_CHARSET};
    BOOL trouve = FALSE;
    lstrcpynW(f.lfFaceName, a, LF_FACESIZE);
    HDC dc = GetDC(NULL);
    EnumFontFamiliesExW(dc, &f, noter_police, (LPARAM)&trouve, 0);
    ReleaseDC(NULL, dc);
    return trouve ? a : b;
}

void dessin_polices(int zoom) {
    static const wchar_t *code, *icones;
    if (!code) {
        code = premiere(L"Cascadia Mono", L"Consolas");
        icones = premiere(L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
    }
    int taille_code = MulDiv(dp(15), zoom, 100);
    const struct { const wchar_t *nom; int taille, graisse; } P[P_NB] = {
        [P_CODE] = {code, taille_code, FW_NORMAL}, [P_CODE_GRAS] = {code, taille_code, FW_BOLD},
        [P_UI] = {L"Segoe UI", dp(13), FW_NORMAL}, [P_UI_GRAS] = {L"Segoe UI Semibold", dp(13), FW_SEMIBOLD},
        [P_PETIT] = {L"Segoe UI", dp(12), FW_NORMAL}, [P_TITRE] = {L"Segoe UI Semibold", dp(28), FW_SEMIBOLD},
        [P_ICONE] = {icones, dp(15), FW_NORMAL}, [P_ICONE_PETITE] = {icones, dp(11), FW_NORMAL},
    };
    HDC dc = GetDC(NULL);
    for (int i = 0; i < P_NB; i++) {
        if (g_polices[i]) DeleteObject(g_polices[i]);
        g_polices[i] = CreateFontW(-P[i].taille, 0, 0, 0, P[i].graisse, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH, P[i].nom);
        HGDIOBJ avant = SelectObject(dc, g_polices[i]);
        TEXTMETRICW m;
        GetTextMetricsW(dc, &m);
        g_hauteurs[i] = m.tmHeight;
        if (i == P_CODE) {
            SIZE t;
            GetTextExtentPoint32W(dc, L"0", 1, &t);
            g_car = t.cx;
            g_ligne = MulDiv(P[i].taille, 160, 100);
            if (g_ligne < m.tmHeight) g_ligne = m.tmHeight;
            g_monte = (g_ligne - m.tmHeight) / 2;
        }
        SelectObject(dc, avant);
    }
    ReleaseDC(NULL, dc);
}

/* ------------------------------------------------------------------ */
/* image                                                              */

static uint32_t *g_px;
static int g_l, g_h;
static RECT g_coupe;

HDC dessin_image(HDC modele, int l, int h) {
    static HBITMAP image;
    if (!g_dc) {
        g_dc = CreateCompatibleDC(modele);
        SetBkMode(g_dc, TRANSPARENT);
    }
    if (l != g_l || h != g_h) {
        BITMAPINFO b = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = l, .biHeight = -h, .biPlanes = 1, .biBitCount = 32}};
        void *px;
        HBITMAP neuve = CreateDIBSection(g_dc, &b, DIB_RGB_COLORS, &px, NULL, 0);
        if (!neuve) return NULL;
        SelectObject(g_dc, neuve);
        if (image) DeleteObject(image);
        image = neuve;
        g_px = px;
        g_l = l;
        g_h = h;
    }
    dessin_couper(NULL);
    return g_dc;
}

void dessin_couper(const RECT *r) {
    RECT tout = {0, 0, g_l, g_h};
    g_coupe = tout;
    if (r) IntersectRect(&g_coupe, r, &tout);
    HRGN zone = CreateRectRgnIndirect(&g_coupe);
    SelectClipRgn(g_dc, zone);
    DeleteObject(zone);
}

static uint32_t meler(uint32_t dessous, uint32_t dessus, int a) {
    uint32_t rb = dessous & 0xFF00FF, v = dessous & 0xFF00, rb2 = dessus & 0xFF00FF, v2 = dessus & 0xFF00;
    int b = 256 - a;
    return (((rb * (uint32_t)b + rb2 * (uint32_t)a) >> 8) & 0xFF00FF) | (((v * (uint32_t)b + v2 * (uint32_t)a) >> 8) & 0xFF00);
}
static void point(int x, int y, Couleur c, int a) {
    if (x < g_coupe.left || x >= g_coupe.right || y < g_coupe.top || y >= g_coupe.bottom || a <= 0) return;
    uint32_t *p = &g_px[(size_t)y * (size_t)g_l + (size_t)x];
    *p = a >= 256 ? c : meler(*p, c, a);
}

void remplir(RECT r, Couleur c) {
    RECT z;
    if (!IntersectRect(&z, &r, &g_coupe)) return;
    GdiFlush();
    for (int y = z.top; y < z.bottom; y++) {
        uint32_t *p = g_px + (size_t)y * (size_t)g_l;
        for (int x = z.left; x < z.right; x++) p[x] = c;
    }
}

void voiler(RECT r, Couleur c, int alpha) {
    RECT z;
    if (!IntersectRect(&z, &r, &g_coupe)) return;
    GdiFlush();
    for (int y = z.top; y < z.bottom; y++)
        for (int x = z.left; x < z.right; x++) point(x, y, c, alpha);
}

void arrondi(RECT r, int rayon, Couleur c) {
    int l = r.right - r.left, h = r.bottom - r.top;
    if (l <= 0 || h <= 0) return;
    if (rayon * 2 > l) rayon = l / 2;
    if (rayon * 2 > h) rayon = h / 2;
    remplir((RECT){r.left, r.top + rayon, r.right, r.bottom - rayon}, c);
    GdiFlush();
    for (int j = 0; j < rayon; j++) {
        int hauts[2] = {r.top + j, r.bottom - 1 - j};
        remplir((RECT){r.left + rayon, hauts[0], r.right - rayon, hauts[0] + 1}, c);
        remplir((RECT){r.left + rayon, hauts[1], r.right - rayon, hauts[1] + 1}, c);
        for (int i = 0; i < rayon; i++) {
            float dx = (float)(rayon - i) - 0.5f, dy = (float)(rayon - j) - 0.5f;
            int a = (int)(((float)rayon - sqrtf(dx * dx + dy * dy) + 0.5f) * 256);
            for (int k = 0; k < 2; k++) {
                point(r.left + i, hauts[k], c, a);
                point(r.right - 1 - i, hauts[k], c, a);
            }
        }
    }
}

void cadre(RECT r, int rayon, Couleur trait, Couleur fond) {
    int e = dp(1);
    arrondi(r, rayon, trait);
    InflateRect(&r, -e, -e);
    arrondi(r, rayon - e, fond);
}

void ombre(RECT r) {
    int e = dp(14), bas = dp(4);
    OffsetRect(&r, 0, bas);
    GdiFlush();
    for (int y = r.top - e; y < r.bottom + e; y++) {
        int dy = y < r.top ? r.top - y : y >= r.bottom ? y - r.bottom + 1 : 0;
        for (int x = r.left - e; x < r.right + e; x++) {
            int dx = x < r.left ? r.left - x : x >= r.right ? x - r.right + 1 : 0;
            if (!dx && !dy) { x = r.right - 1; continue; }
            float d = 1 - sqrtf((float)(dx * dx + dy * dy)) / (float)e;
            if (d > 0) point(x, y, 0, (int)(d * d * g_force_ombre));
        }
    }
}

void vague(int x, int y, int l, Couleur c) {
    GdiFlush();
    float pas = (float)dp(3);
    for (int i = 0; i < l; i++) {
        float t = fmodf((float)i, pas * 2), v = t < pas ? t : pas * 2 - t; /* dents de scie */
        for (int j = -1; j <= dp(4); j++) {
            float d = fabsf((float)j - v * 0.8f);
            point(x + i, y + j, c, (int)((1.15f - d) * 256 * 0.9f));
        }
    }
}

/* ------------------------------------------------------------------ */
/* texte                                                              */

int largeur(int police, const wchar_t *s, int n) {
    SIZE t = {0, 0};
    if (n < 0) n = (int)wcslen(s);
    HDC dc = g_dc ? g_dc : GetDC(NULL);
    HGDIOBJ avant = SelectObject(dc, g_polices[police]);
    GetTextExtentPoint32W(dc, s, n, &t);
    SelectObject(dc, avant);
    if (!g_dc) ReleaseDC(NULL, dc);
    return t.cx;
}
int hauteur(int police) { return g_hauteurs[police]; }

static void choisir(int police, Couleur c) {
    SelectObject(g_dc, g_polices[police]);
    SetTextColor(g_dc, RGB(c >> 16 & 255, c >> 8 & 255, c & 255));
}

void ecrire(int police, int x, int y, const wchar_t *s, int n, Couleur c) {
    choisir(police, c);
    ExtTextOutW(g_dc, x, y, 0, NULL, s, (UINT)(n < 0 ? (int)wcslen(s) : n), NULL);
}

void ecrire_dans(int police, RECT r, const wchar_t *s, Couleur c, int alignement) {
    choisir(police, c);
    static const UINT A[] = {DT_LEFT, DT_CENTER, DT_RIGHT};
    DrawTextW(g_dc, s, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | A[alignement]);
}

int paragraphe(int police, RECT r, const wchar_t *s, Couleur c, BOOL mesurer) {
    choisir(police, c);
    return DrawTextW(g_dc, s, -1, &r, DT_WORDBREAK | DT_NOPREFIX | (mesurer ? DT_CALCRECT : 0));
}

void ecrire_code(int x, int y, const u16 *s, int n, Couleur c, BOOL gras) {
    int pas[256];
    choisir(gras ? P_CODE_GRAS : P_CODE, c);
    for (int i = 0; i < 256; i++) pas[i] = g_car;
    for (int i = 0; i < n;) {
        int k = n - i > 256 ? 256 : n - i;
        if (k == 256 && (s[i + 255] & 0xFC00) == 0xD800) k--;
        ExtTextOutW(g_dc, x + i * g_car, y, 0, NULL, (const wchar_t *)s + i, (UINT)k, pas);
        i += k;
    }
}
