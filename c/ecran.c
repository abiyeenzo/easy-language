#include "ecran.h"

#include <string.h>

Ecran g_ecran;

static void touche(int code, int appui) {
    if (code <= 0 || code >= TOUCHE_MAX) return;
    g_ecran.enfoncees[code] = (uint8_t)appui;
    if (appui) g_ecran.frappees[code] = 1;
}

static void clic(int appui) {
    g_ecran.clic = appui;
    if (appui) g_ecran.clic_bref = 1;
}

static void tout_relacher(void) {
    memset(g_ecran.enfoncees, 0, sizeof(g_ecran.enfoncees));
    g_ecran.clic = 0;
}

#if defined(_WIN32)
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>

static HWND g_fenetre;
static BITMAPINFO g_format;
static const uint32_t *g_image;

static int code_touche(WPARAM vk) {
    switch (vk) {
        case VK_LEFT: return TOUCHE_GAUCHE;
        case VK_RIGHT: return TOUCHE_DROITE;
        case VK_UP: return TOUCHE_HAUT;
        case VK_DOWN: return TOUCHE_BAS;
        case VK_SPACE: return TOUCHE_ESPACE;
        case VK_RETURN: return TOUCHE_ENTREE;
        case VK_ESCAPE: return TOUCHE_ECHAP;
        default:
            if (vk >= 'A' && vk <= 'Z') return (int)(vk - 'A' + 'a');
            if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return (int)(vk - VK_NUMPAD0 + '0');
            return vk >= '0' && vk <= '9' ? (int)vk : 0;
    }
}

static void peindre(HDC dc) {
    if (!g_image) return;
    int l = (int)g_format.bmiHeader.biWidth, h = -(int)g_format.bmiHeader.biHeight;
    SetDIBitsToDevice(dc, 0, 0, (DWORD)l, (DWORD)h, 0, 0, 0, (UINT)h, g_image, &g_format, DIB_RGB_COLORS);
}

static LRESULT CALLBACK procedure(HWND f, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_KEYDOWN: if (!(lp & (1 << 30))) touche(code_touche(wp), 1); return 0;
        case WM_KEYUP: touche(code_touche(wp), 0); return 0;
        case WM_LBUTTONDOWN: SetCapture(f); clic(1); return 0;
        case WM_LBUTTONUP: ReleaseCapture(); clic(0); return 0;
        case WM_MOUSEMOVE: g_ecran.souris_x = GET_X_LPARAM(lp); g_ecran.souris_y = GET_Y_LPARAM(lp); return 0;
        case WM_KILLFOCUS: tout_relacher(); return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            peindre(BeginPaint(f, &ps));
            EndPaint(f, &ps);
            return 0;
        }
        case WM_CLOSE: g_ecran.ouvert = 0; DestroyWindow(f); return 0;
        case WM_DESTROY: g_fenetre = NULL; return 0;
        default: return DefWindowProcW(f, msg, wp, lp);
    }
}

/* winmm.dll n'est prise que dans le dossier de Windows : liee au programme,
   elle serait d'abord cherchee a cote de lui. */
static void precision_horloge(void) {
    HMODULE m = LoadLibraryExW(L"winmm.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    UINT(WINAPI *debut)(UINT) = m ? (UINT(WINAPI *)(UINT))(void *)GetProcAddress(m, "timeBeginPeriod") : NULL;
    if (debut) debut(1);
}

const char *ecran_ouvrir(const char *titre, int largeur, int hauteur) {
    static int classe;
    HINSTANCE module = GetModuleHandleW(NULL);
    if (!classe) {
        WNDCLASSW c = {0};
        c.lpfnWndProc = procedure;
        c.hInstance = module;
        c.hCursor = LoadCursor(NULL, IDC_ARROW);
        c.hIcon = LoadIconW(module, MAKEINTRESOURCEW(1));
        c.lpszClassName = L"EasyLanguageDessin";
        if (!RegisterClassW(&c)) return "impossible de creer la fenetre";
        classe = 1;
        precision_horloge();
    }
    wchar_t t[256];
    if (!MultiByteToWideChar(CP_UTF8, 0, titre, -1, t, 256)) wcscpy(t, L"Easy Language");
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = {0, 0, largeur, hauteur};
    AdjustWindowRect(&r, style, FALSE);
    memset(&g_format, 0, sizeof(g_format));
    g_format.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_format.bmiHeader.biWidth = largeur;
    g_format.bmiHeader.biHeight = -hauteur;
    g_format.bmiHeader.biPlanes = 1;
    g_format.bmiHeader.biBitCount = 32;
    g_fenetre = CreateWindowExW(0, L"EasyLanguageDessin", t, style, CW_USEDEFAULT, CW_USEDEFAULT,
                                r.right - r.left, r.bottom - r.top, NULL, NULL, module, NULL);
    if (!g_fenetre) return "impossible de creer la fenetre";
    ShowWindow(g_fenetre, SW_SHOW);
    SetForegroundWindow(g_fenetre);
    g_ecran.ouvert = 1;
    return NULL;
}

void ecran_montrer(const uint32_t *pixels, int largeur, int hauteur) {
    (void)largeur; (void)hauteur;
    g_image = pixels;
    HDC dc = GetDC(g_fenetre);
    peindre(dc);
    ReleaseDC(g_fenetre, dc);
}

void ecran_evenements(void) {
    MSG m;
    while (g_fenetre && PeekMessageW(&m, g_fenetre, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
}

void ecran_fermer(void) {
    g_ecran.ouvert = 0;
    if (g_fenetre) DestroyWindow(g_fenetre);
    g_image = NULL;
}

static double secondes(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return (double)t.QuadPart / (double)f.QuadPart;
}
static void attendre(double s) { Sleep((DWORD)(s * 1000)); }

#else
#include <time.h>

static double secondes(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
/* nanosleep y occuperait le processeur. */
EM_JS(int, dormir, (double ms), {
    if (!globalThis.ENTREES) return 0;
    Atomics.wait(ENTREES, ENTREES.length - 1, 0, ms);
    return 1;
});
#endif
static void attendre(double s) {
#ifdef __EMSCRIPTEN__
    if (dormir(s * 1000)) return;
#endif
    struct timespec t = {0, (long)(s * 1e9)};
    nanosleep(&t, NULL);
}

#if defined(__EMSCRIPTEN__)

/* L'execution se fait dans un travailleur : la page affiche les images. */
EM_JS(void, envoyer_image, (const uint32_t *pixels, int largeur, int hauteur), {
    if (typeof postMessage !== 'function') return;
    const o = HEAPU32.slice(pixels >> 2, (pixels >> 2) + largeur * hauteur);
    for (let i = 0; i < o.length; i++) {
        const p = o[i];
        o[i] = 0xff000000 | (p & 0xff00) | ((p >> 16) & 0xff) | ((p & 0xff) << 16);
    }
    postMessage({ image: o.buffer, largeur, hauteur }, [o.buffer]);
});

/* Aucun message n'arrive pendant l'execution : la page ecrit l'etat du clavier
   et de la souris dans une memoire partagee, si le navigateur l'autorise.
   Cases : x, y, clic, clic bref, touches tenues, touches frappees. */
EM_JS(void, lire_entrees, (uint8_t *enfoncees, uint8_t *frappees, int *souris, int max), {
    const e = globalThis.ENTREES;
    if (!e) return;
    for (let i = 0; i < 3; i++) HEAP32[(souris >> 2) + i] = Atomics.load(e, i);
    HEAP32[(souris >> 2) + 3] = Atomics.exchange(e, 3, 0);
    for (let t = 1; t < max; t++) {
        HEAPU8[enfoncees + t] = Atomics.load(e, 4 + t);
        HEAPU8[frappees + t] = Atomics.exchange(e, 4 + max + t, 0);
    }
});

const char *ecran_ouvrir(const char *titre, int largeur, int hauteur) {
    (void)titre; (void)largeur; (void)hauteur;
    g_ecran.ouvert = 1;
    return NULL;
}
void ecran_montrer(const uint32_t *pixels, int largeur, int hauteur) { envoyer_image(pixels, largeur, hauteur); }
void ecran_evenements(void) {
    int souris[4] = {g_ecran.souris_x, g_ecran.souris_y, 0, 0};
    memset(g_ecran.enfoncees, 0, sizeof(g_ecran.enfoncees));
    memset(g_ecran.frappees, 0, sizeof(g_ecran.frappees));
    lire_entrees(g_ecran.enfoncees, g_ecran.frappees, souris, TOUCHE_MAX);
    g_ecran.souris_x = souris[0];
    g_ecran.souris_y = souris[1];
    g_ecran.clic = souris[2];
    g_ecran.clic_bref = souris[3];
}
void ecran_fermer(void) { g_ecran.ouvert = 0; }

#elif __has_include(<X11/Xlib.h>)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>

#define FONCTIONS_X(X) \
    X(XOpenDisplay) X(XCreateSimpleWindow) X(XStoreName) X(XSelectInput) X(XInternAtom) X(XSetWMProtocols) \
    X(XSetWMNormalHints) X(XMapWindow) X(XCreateGC) X(XCreateImage) X(XPutImage) X(XPending) X(XNextEvent) \
    X(XLookupKeysym) X(XkbSetDetectableAutoRepeat) X(XDestroyWindow) X(XFree) X(XFreeGC) X(XFlush) X(XCloseDisplay)
Bool XkbSetDetectableAutoRepeat(Display *, Bool, Bool *);

static struct {
#define X(nom) __typeof__(nom) *nom;
    FONCTIONS_X(X)
#undef X
} x;
static Display *g_affichage;
static Window g_fenetre;
static GC g_gc;
static Atom g_fermeture;

static const char *charger_x(void) {
    static void *bibliotheque;
    if (bibliotheque) return NULL;
    void *b = dlopen("libX11.so.6", RTLD_NOW);
    if (!b) return "aucun affichage graphique sur cet ordinateur (libX11 absente)";
#define X(nom) if (!(*(void **)&x.nom = dlsym(b, #nom))) return "libX11 trop ancienne";
    FONCTIONS_X(X)
#undef X
    bibliotheque = b;
    return NULL;
}

const char *ecran_ouvrir(const char *titre, int largeur, int hauteur) {
    const char *erreur = charger_x();
    if (erreur) return erreur;
    g_affichage = x.XOpenDisplay(NULL);
    if (!g_affichage) return "aucun ecran graphique disponible";
    int e = DefaultScreen(g_affichage);
    if (DefaultDepth(g_affichage, e) < 24) { x.XCloseDisplay(g_affichage); return "ecran sans couleurs 24 bits"; }
    g_fenetre = x.XCreateSimpleWindow(g_affichage, RootWindow(g_affichage, e), 0, 0, (unsigned)largeur, (unsigned)hauteur, 0, 0, 0);
    XSizeHints taille = {0};
    taille.flags = PMinSize | PMaxSize;
    taille.min_width = taille.max_width = largeur;
    taille.min_height = taille.max_height = hauteur;
    x.XSetWMNormalHints(g_affichage, g_fenetre, &taille);
    x.XStoreName(g_affichage, g_fenetre, titre);
    x.XSelectInput(g_affichage, g_fenetre, KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | FocusChangeMask);
    g_fermeture = x.XInternAtom(g_affichage, "WM_DELETE_WINDOW", False);
    x.XSetWMProtocols(g_affichage, g_fenetre, &g_fermeture, 1);
    x.XkbSetDetectableAutoRepeat(g_affichage, True, NULL);
    g_gc = x.XCreateGC(g_affichage, g_fenetre, 0, NULL);
    x.XMapWindow(g_affichage, g_fenetre);
    x.XFlush(g_affichage);
    g_ecran.ouvert = 1;
    return NULL;
}

void ecran_montrer(const uint32_t *pixels, int largeur, int hauteur) {
    int e = DefaultScreen(g_affichage);
    XImage *i = x.XCreateImage(g_affichage, DefaultVisual(g_affichage, e), (unsigned)DefaultDepth(g_affichage, e), ZPixmap, 0,
                               (char *)(uintptr_t)pixels, (unsigned)largeur, (unsigned)hauteur, 32, largeur * 4);
    if (!i) return;
    x.XPutImage(g_affichage, g_fenetre, g_gc, i, 0, 0, 0, 0, (unsigned)largeur, (unsigned)hauteur);
    x.XFree(i);
    x.XFlush(g_affichage);
}

static int code_touche(XKeyEvent *e) {
    for (int i = 0; i < 2; i++) { /* sur un clavier azerty, les chiffres sont au second niveau */
        KeySym k = x.XLookupKeysym(e, i);
        switch (k) {
            case XK_Left: return TOUCHE_GAUCHE;
            case XK_Right: return TOUCHE_DROITE;
            case XK_Up: return TOUCHE_HAUT;
            case XK_Down: return TOUCHE_BAS;
            case XK_space: return TOUCHE_ESPACE;
            case XK_Return: case XK_KP_Enter: return TOUCHE_ENTREE;
            case XK_Escape: return TOUCHE_ECHAP;
            default: break;
        }
        if ((k >= 'a' && k <= 'z') || (k >= '0' && k <= '9')) return (int)k;
        if (k >= XK_KP_0 && k <= XK_KP_9) return (int)(k - XK_KP_0 + '0');
    }
    return 0;
}

void ecran_fermer(void) {
    if (!g_ecran.ouvert) return;
    g_ecran.ouvert = 0;
    x.XFreeGC(g_affichage, g_gc);
    x.XDestroyWindow(g_affichage, g_fenetre);
    x.XCloseDisplay(g_affichage);
}

void ecran_evenements(void) {
    while (g_ecran.ouvert && x.XPending(g_affichage)) {
        XEvent e;
        x.XNextEvent(g_affichage, &e);
        switch (e.type) {
            case KeyPress: { int c = code_touche(&e.xkey); if (!g_ecran.enfoncees[c]) touche(c, 1); break; }
            case KeyRelease: touche(code_touche(&e.xkey), 0); break;
            case ButtonPress: if (e.xbutton.button == 1) clic(1); break;
            case ButtonRelease: if (e.xbutton.button == 1) clic(0); break;
            case MotionNotify: g_ecran.souris_x = e.xmotion.x; g_ecran.souris_y = e.xmotion.y; break;
            case FocusOut: tout_relacher(); break;
            case ClientMessage: if ((Atom)e.xclient.data.l[0] == g_fermeture) ecran_fermer(); break;
            default: break;
        }
    }
}

#else
const char *ecran_ouvrir(const char *titre, int largeur, int hauteur) {
    (void)titre; (void)largeur; (void)hauteur;
    return "cette version d'Easy Language ne sait pas ouvrir de fenetre";
}
void ecran_montrer(const uint32_t *pixels, int largeur, int hauteur) { (void)pixels; (void)largeur; (void)hauteur; }
void ecran_evenements(void) {}
void ecran_fermer(void) {}
#endif
#endif

void ecran_cadencer(void) {
    static double prochaine;
    double t = secondes();
    if (prochaine > t && prochaine - t < 0.1) attendre(prochaine - t);
    else prochaine = t;
    prochaine += 1.0 / 60;
}
