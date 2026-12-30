/* Editeur : journal, fichiers, execution des programmes, reglages. */
#include "editeur.h"

#include <shlobj.h>
#include <stdio.h>
#include <wincrypt.h>
#include <winhttp.h>

#define FICHIER_MAX (32u << 20)
#define CLE L"Software\\EasyLanguage\\Editeur"

HWND g_fenetre;

void *allouer(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) {
        MessageBoxW(g_fenetre, L"La mémoire de l'ordinateur est pleine. Fermez d'autres programmes puis recommencez.", NOM_EDITEUR, MB_ICONERROR);
        ExitProcess(1);
    }
    return p;
}

/* _vsnwprintf ne termine pas un texte coupe. */
void formater(wchar_t *dehors, size_t taille, const wchar_t *format, ...) {
    va_list args;
    va_start(args, format);
    _vsnwprintf(dehors, taille - 1, format, args);
    dehors[taille - 1] = 0;
    va_end(args);
}

/* ------------------------------------------------------------------ */
/* journal                                                            */

static wchar_t g_journal[MAX_PATH];
/* Dans un paquet du Store, Windows range %APPDATA% ailleurs : les autres
   programmes ne trouvent le journal que par son vrai chemin. */
const wchar_t *journal_chemin(void) {
    static wchar_t vrai[MAX_PATH + 8];
    if (!du_store()) return g_journal;
    HANDLE f = CreateFileW(g_journal, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return g_journal;
    DWORD n = GetFinalPathNameByHandleW(f, vrai, MAX_PATH + 8, 0);
    CloseHandle(f);
    return n && n < MAX_PATH + 8 ? vrai + (wcsncmp(vrai, L"\\\\?\\", 4) ? 0 : 4) : g_journal;
}

void journaliser(const wchar_t *format, ...) {
    if (!g_journal[0]) return;
    wchar_t texte[2048], ligne[2200];
    va_list args;
    va_start(args, format);
    _vsnwprintf(texte, 2047, format, args);
    texte[2047] = 0;
    va_end(args);
    SYSTEMTIME t;
    GetLocalTime(&t);
    formater(ligne, 2200, L"%04d-%02d-%02d %02d:%02d:%02d  %s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, texte);
    char *u = en_utf8(ligne, -1);
    HANDLE f = CreateFileW(g_journal, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD ecrit;
        WriteFile(f, u, (DWORD)strlen(u), &ecrit, NULL);
        CloseHandle(f);
    }
    free(u);
}

static LONG WINAPI plantage(EXCEPTION_POINTERS *info) {
    static LONG deja;
    if (InterlockedExchange(&deja, 1)) return EXCEPTION_EXECUTE_HANDLER;
    journaliser(L"Plantage : code 0x%08lX, adresse %p", (unsigned long)info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress);
    MessageBoxW(NULL, L"L'éditeur a rencontré une erreur et doit se fermer.\n\nLes détails sont dans le journal : %APPDATA%\\EasyLanguage\\editeur.log",
                NOM_EDITEUR, MB_ICONERROR);
    return EXCEPTION_EXECUTE_HANDLER;
}

void journal_ouvrir(void) {
    wchar_t dossier[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, dossier)) && wcslen(dossier) < MAX_PATH - 40) {
        wcscat(dossier, L"\\EasyLanguage");
        CreateDirectoryW(dossier, NULL);
        formater(g_journal, MAX_PATH, L"%s\\editeur.log", dossier);
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (GetFileAttributesExW(g_journal, GetFileExInfoStandard, &d) && d.nFileSizeLow > 512 * 1024) DeleteFileW(g_journal);
    }
    SetUnhandledExceptionFilter(plantage);
}

/* ------------------------------------------------------------------ */
/* fichiers                                                           */

static wchar_t *convertir(UINT page, DWORD options, const char *s, int n, int *taille) {
    int k = n ? MultiByteToWideChar(page, options, s, n, NULL, 0) : 0;
    if (n && !k) return NULL;
    wchar_t *r = allouer(((size_t)k + 1) * sizeof(wchar_t));
    if (k) MultiByteToWideChar(page, options, s, n, r, k);
    if (taille) *taille = k;
    return r;
}
wchar_t *en_large(const char *s, int n) { return convertir(CP_UTF8, 0, s, n < 0 ? (int)strlen(s) : n, NULL); }

char *en_utf8(const wchar_t *s, int n) {
    if (n < 0) n = (int)wcslen(s);
    int k = n ? WideCharToMultiByte(CP_UTF8, 0, s, n, NULL, 0, NULL, NULL) : 0;
    char *r = allouer((size_t)k + 1);
    if (k) WideCharToMultiByte(CP_UTF8, 0, s, n, r, k, NULL, NULL);
    return r;
}

wchar_t *fichier_lire(const wchar_t *chemin, int *n) {
    HANDLE f = CreateFileW(chemin, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER taille;
    wchar_t *r = NULL;
    if (GetFileSizeEx(f, &taille) && taille.QuadPart < FICHIER_MAX) {
        char *s = allouer((size_t)taille.QuadPart + 1);
        DWORD lu = 0;
        if (ReadFile(f, s, (DWORD)taille.QuadPart, &lu, NULL)) {
            r = convertir(CP_UTF8, MB_ERR_INVALID_CHARS, s, (int)lu, n);
            if (!r) r = convertir(1252, 0, s, (int)lu, n); /* ancien fichier du Bloc-notes */
        }
        free(s);
    }
    CloseHandle(f);
    return r;
}

BOOL fichier_ecrire(const wchar_t *chemin, const wchar_t *s, int n) {
    wchar_t provisoire[MAX_PATH + 8];
    formater(provisoire, MAX_PATH + 8, L"%s.~elg", chemin);
    char *u = en_utf8(s, n);
    DWORD ecrit = 0, taille = (DWORD)strlen(u);
    BOOL existe = GetFileAttributesW(chemin) != INVALID_FILE_ATTRIBUTES, ok = FALSE, plein = FALSE;
    HANDLE f = CreateFileW(provisoire, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        ok = WriteFile(f, u, taille, &ecrit, NULL) && ecrit == taille && FlushFileBuffers(f);
        plein = !ok;
        CloseHandle(f);
        ok = ok && (existe ? ReplaceFileW(chemin, provisoire, NULL, 0, NULL, NULL) : MoveFileExW(provisoire, chemin, 0));
        if (!ok) DeleteFileW(provisoire);
    }
    /* dossier ou disque qui refuse le remplacement : ecriture directe, sauf
       disque plein, ou l'ancien fichier serait perdu aussi */
    if (!ok && !plein) {
        f = CreateFileW(chemin, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            ok = WriteFile(f, u, taille, &ecrit, NULL) && ecrit == taille;
            CloseHandle(f);
        }
    }
    if (!ok) journaliser(L"Enregistrement impossible (code %lu) : %s", (unsigned long)GetLastError(), chemin);
    free(u);
    return ok;
}

FILETIME fichier_date(const wchar_t *chemin) {
    WIN32_FILE_ATTRIBUTE_DATA d = {0};
    GetFileAttributesExW(chemin, GetFileExInfoStandard, &d);
    return d.ftLastWriteTime;
}

void chemin_voisin(const wchar_t *nom, wchar_t *dehors) {
    wchar_t soi[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, soi, MAX_PATH);
    wchar_t *barre = wcsrchr(soi, L'\\');
    if (barre) barre[1] = 0;
    formater(dehors, MAX_PATH, L"%s%s", soi, nom);
}

wchar_t *biblio_lire(const char *module) {
    wchar_t nom[128], chemin[MAX_PATH];
    if (strspn(module, "abcdefghijklmnopqrstuvwxyz0123456789_") != strlen(module) || strlen(module) > 60) return NULL;
    formater(nom, 128, L"bibliotheque\\%hs.elg", module);
    chemin_voisin(nom, chemin);
    int n;
    return fichier_lire(chemin, &n);
}

void biblio_modules(char *noms, size_t taille) {
    wchar_t motif[MAX_PATH];
    chemin_voisin(L"bibliotheque\\*.elg", motif);
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(motif, &d);
    size_t k = 0;
    noms[0] = 0;
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char *u = en_utf8(d.cFileName, (int)wcslen(d.cFileName) - 4);
        if (k + strlen(u) + 2 < taille) k += (size_t)snprintf(noms + k, taille - k, "%s ", u);
        free(u);
    } while (FindNextFileW(h, &d));
    FindClose(h);
}

/* ------------------------------------------------------------------ */
/* execution                                                          */

static HANDLE g_travail, g_entree, g_processus;
static BOOL g_actif;

BOOL processus_actif(void) { return g_actif; }

/* Ferme avec l'editeur : un programme sans fenetre tournerait sinon sans fin. */
static BOOL creer(wchar_t *commande, const wchar_t *dossier, HANDLE *entree, HANDLE *sortie, HANDLE *processus) {
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE el, ee, sl, se;
    /* large : la fenetre ne doit pas attendre un programme qui ne lit rien */
    if (!CreatePipe(&el, &ee, &sa, 1 << 20)) return FALSE;
    if (!CreatePipe(&sl, &se, &sa, 0)) { CloseHandle(el); CloseHandle(ee); return FALSE; }
    SetHandleInformation(ee, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(sl, HANDLE_FLAG_INHERIT, 0);

    /* seuls ces deux tuyaux sont transmis : sinon deux lancements simultanes
       se garderaient mutuellement ouverts */
    HANDLE transmis[2] = {el, se};
    SIZE_T taille = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &taille);
    STARTUPINFOEXW si = {0};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = el;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = se;
    si.lpAttributeList = allouer(taille);
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &taille);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, transmis, sizeof(transmis), NULL, NULL);
    PROCESS_INFORMATION pi = {0};
    BOOL ok = CreateProcessW(NULL, commande, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, NULL, dossier, &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(si.lpAttributeList);
    free(si.lpAttributeList);
    CloseHandle(el);
    CloseHandle(se);
    if (!ok) {
        journaliser(L"Lancement impossible (code %lu) : %s", (unsigned long)GetLastError(), commande);
        CloseHandle(ee);
        CloseHandle(sl);
        return FALSE;
    }
    if (!g_travail) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION l = {0};
        l.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        g_travail = CreateJobObjectW(NULL, NULL);
        SetInformationJobObject(g_travail, JobObjectExtendedLimitInformation, &l, sizeof(l));
    }
    AssignProcessToJobObject(g_travail, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    *entree = ee;
    *sortie = sl;
    *processus = pi.hProcess;
    return TRUE;
}

typedef struct { HANDLE sortie, processus; } Ecoute;

volatile LONG g_sorties_en_attente;

static DWORD WINAPI ecouter(LPVOID p) {
    Ecoute *e = p;
    char tampon[16384];
    DWORD lu;
    int garde = 0;
    while (ReadFile(e->sortie, tampon + garde, sizeof(tampon) - (DWORD)garde, &lu, NULL) && lu) {
        int n = garde + (int)lu, fin = n;
        /* un caractere accentue peut etre coupe entre deux lectures */
        for (int i = 1; i <= 3 && i <= n; i++) {
            unsigned char c = (unsigned char)tampon[n - i];
            if ((c & 0xC0) == 0x80) continue;
            if ((c >= 0xF0 && i < 4) || (c >= 0xE0 && i < 3) || (c >= 0xC0 && i < 2)) fin = n - i;
            break;
        }
        /* un programme qui ecrit sans fin ne doit pas noyer la fenetre */
        while (g_sorties_en_attente > 8) Sleep(5);
        InterlockedIncrement(&g_sorties_en_attente);
        PostMessageW(g_fenetre, WM_SORTIE, 0, (LPARAM)en_large(tampon, fin));
        garde = n - fin;
        memmove(tampon, tampon + fin, (size_t)garde);
    }
    DWORD code = 0;
    WaitForSingleObject(e->processus, INFINITE);
    GetExitCodeProcess(e->processus, &code);
    CloseHandle(e->sortie);
    PostMessageW(g_fenetre, WM_TERMINE, code, 0);
    free(e);
    return 0;
}

BOOL processus_lancer(Tache tache, const wchar_t *fichier, const wchar_t *suite) {
    if (g_actif) return FALSE;
    wchar_t exe[MAX_PATH], commande[4 * MAX_PATH], dossier[MAX_PATH];
    chemin_voisin(tache == DEBOGUER ? L"easy_debogueur.exe" : L"easylang.exe", exe);
    if (tache == CONSTRUIRE) formater(commande, 4 * MAX_PATH, L"\"%s\" construire \"%s\" \"%s\"", exe, fichier, suite);
    else formater(commande, 4 * MAX_PATH, L"\"%s\" \"%s\"%s", exe, fichier, suite ? suite : L"");
    formater(dossier, MAX_PATH, L"%s", fichier);
    wchar_t *barre = wcsrchr(dossier, L'\\');
    if (barre) barre[barre == wcschr(dossier, L'\\') ? 1 : 0] = 0;
    HANDLE lecture;
    if (!creer(commande, barre ? dossier : NULL, &g_entree, &lecture, &g_processus)) return FALSE;
    g_actif = TRUE;
    journaliser(L"Lancement : %s", commande);
    Ecoute *e = allouer(sizeof(*e));
    e->sortie = lecture;
    e->processus = g_processus;
    CloseHandle(CreateThread(NULL, 0, ecouter, e, 0, NULL));
    return TRUE;
}

void processus_fini(void) {
    if (g_entree) CloseHandle(g_entree);
    if (g_processus) CloseHandle(g_processus);
    g_entree = g_processus = NULL;
    g_actif = FALSE;
}

void processus_arreter(void) { if (g_actif) TerminateProcess(g_processus, 1); }

void processus_repondre(const wchar_t *ligne) {
    if (!g_actif) return;
    char *u = en_utf8(ligne, -1);
    DWORD ecrit;
    WriteFile(g_entree, u, (DWORD)strlen(u), &ecrit, NULL);
    WriteFile(g_entree, "\n", 1, &ecrit, NULL);
    free(u);
}

/* ------------------------------------------------------------------ */
/* verification pendant la frappe                                     */

typedef struct { char *source; unsigned version; } Demande;

static DWORD WINAPI verifier(LPVOID p) {
    Demande *d = p;
    wchar_t exe[MAX_PATH], commande[MAX_PATH + 32];
    chemin_voisin(L"easylang.exe", exe);
    formater(commande, MAX_PATH + 32, L"\"%s\" verifier -", exe);
    HANDLE entree, sortie, processus;
    char *r = allouer(1);
    size_t n = 0;
    if (creer(commande, NULL, &entree, &sortie, &processus)) {
        /* rien n'est ecrit avant la fin de la lecture : pas de blocage croise */
        DWORD ecrit, lu;
        WriteFile(entree, d->source, (DWORD)strlen(d->source), &ecrit, NULL);
        CloseHandle(entree);
        char tampon[4096];
        while (ReadFile(sortie, tampon, sizeof(tampon), &lu, NULL) && lu && n < 1u << 20) {
            r = realloc(r, n + lu + 1);
            if (!r) ExitProcess(1);
            memcpy(r + n, tampon, lu);
            n += lu;
            r[n] = 0;
        }
        CloseHandle(sortie);
        if (WaitForSingleObject(processus, 3000) != WAIT_OBJECT_0) TerminateProcess(processus, 1);
        CloseHandle(processus);
    }
    PostMessageW(g_fenetre, WM_FAUTES, d->version, (LPARAM)en_large(r, -1));
    free(r);
    free(d->source);
    free(d);
    return 0;
}

void verifier_programme(const wchar_t *s, int n, unsigned version) {
    Demande *d = allouer(sizeof(*d));
    d->source = en_utf8(s, n);
    d->version = version;
    CloseHandle(CreateThread(NULL, 0, verifier, d, 0, NULL));
}

/* ------------------------------------------------------------------ */
/* mises a jour                                                       */

#define MAJ_MAX (64u << 20)
#define INSTALLATEUR "EasyLanguage-installateur.exe"

/* Fichier verifie, garde ouvert : personne ne peut le changer avant son lancement. */
static HANDLE g_maj = INVALID_HANDLE_VALUE;
static wchar_t g_maj_chemin[MAX_PATH];
static volatile LONG g_maj_prete, g_maj_cherche;

/* Chargee depuis le dossier de Windows : liee au programme, une winhttp.dll
   posee a cote de l'editeur passerait avant. */
#define WINHTTP(x) x(WinHttpOpen) x(WinHttpConnect) x(WinHttpOpenRequest) x(WinHttpSendRequest) x(WinHttpReceiveResponse) \
    x(WinHttpQueryHeaders) x(WinHttpReadData) x(WinHttpCloseHandle)
#define DECLARER(nom) static __typeof__(&nom) p_##nom;
WINHTTP(DECLARER)

static BOOL winhttp_charger(void) {
    HMODULE m = LoadLibraryExW(L"winhttp.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    BOOL ok = m != NULL;
#define PRENDRE(nom) ok = ok && (p_##nom = (__typeof__(&nom))(void *)GetProcAddress(m, #nom)) != NULL;
    WINHTTP(PRENDRE)
    return ok;
}

/* Lit une page en HTTPS, au plus max octets. NULL si elle manque. */
static char *telecharger(const wchar_t *site, const wchar_t *page, DWORD max, DWORD *n) {
    DWORD lu = 0, code = 0, k = sizeof(code), place = 0;
    char *r = NULL;
    BOOL ok = FALSE;
    *n = 0;
    if (!winhttp_charger()) return NULL;
    HINTERNET s = p_WinHttpOpen(L"EasyLanguage", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    HINTERNET c = s ? p_WinHttpConnect(s, site, INTERNET_DEFAULT_HTTPS_PORT, 0) : NULL;
    HINTERNET q = c ? p_WinHttpOpenRequest(c, L"GET", page, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (q && p_WinHttpSendRequest(q, NULL, 0, NULL, 0, 0, 0) && p_WinHttpReceiveResponse(q, NULL) &&
        p_WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &k, NULL) && code == 200) {
        for (;;) {
            if (place - *n < 65536) {
                char *plus = realloc(r, (place += place + 131072) + 1);
                if (!plus) break;
                r = plus;
            }
            if (!p_WinHttpReadData(q, r + *n, 65536, &lu)) break;
            if (!lu) { ok = TRUE; break; }
            if ((*n += lu) > max) break;
        }
    }
    if (q) p_WinHttpCloseHandle(q);
    if (c) p_WinHttpCloseHandle(c);
    if (s) p_WinHttpCloseHandle(s);
    if (!ok) { free(r); journaliser(L"Mise à jour : pas de réponse de %s (code %lu)", site, (unsigned long)code); return NULL; }
    r[*n] = 0;
    return r;
}

/* Empreinte SHA-256 d'un fichier ouvert, en hexadecimal. */
static BOOL empreinte(HANDLE f, char hexa[65]) {
    HCRYPTPROV p = 0;
    HCRYPTHASH h = 0;
    BYTE t[65536], e[32];
    DWORD lu, k = sizeof(e);
    BOOL ok = CryptAcquireContextW(&p, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) && CryptCreateHash(p, CALG_SHA_256, 0, 0, &h);
    while (ok) {
        ok = ReadFile(f, t, sizeof(t), &lu, NULL);
        if (!ok || !lu) break;
        ok = CryptHashData(h, t, lu, 0);
    }
    ok = ok && CryptGetHashParam(h, HP_HASHVAL, e, &k, 0) && k == sizeof(e);
    for (int i = 0; ok && i < 32; i++) snprintf(hexa + 2 * i, 3, "%02x", e[i]);
    if (h) CryptDestroyHash(h);
    if (p) CryptReleaseContext(p, 0);
    return ok;
}

/* Paquet du Microsoft Store : c'est lui qui met a jour. */
BOOL du_store(void) {
    typedef LONG(WINAPI * Nom)(UINT32 *, PWSTR);
    static int reponse = -1;
    if (reponse < 0) {
        Nom nom = (Nom)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCurrentPackageFullName");
        UINT32 n = 0;
        reponse = nom && nom(&n, NULL) == ERROR_INSUFFICIENT_BUFFER;
    }
    return reponse;
}

/* Copie posee par l'installateur : elle seule sait se remplacer. */
static BOOL installee(void) {
    wchar_t c[MAX_PATH];
    chemin_voisin(L"unins000.exe", c);
    return GetFileAttributesW(c) != INVALID_FILE_ATTRIBUTES;
}

/* Garde le fichier recu s'il est bien celui annonce. */
static BOOL garder_maj(const char *attendue) {
    char hexa[65];
    g_maj = CreateFileW(g_maj_chemin, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (g_maj == INVALID_HANDLE_VALUE) return FALSE;
    if (empreinte(g_maj, hexa) && !memcmp(hexa, attendue, 64)) return TRUE;
    CloseHandle(g_maj);
    g_maj = INVALID_HANDLE_VALUE;
    return FALSE;
}

static BOOL preparer_maj(const wchar_t *numero, const char *attendue) {
    wchar_t page[200], dossier[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, dossier)) || wcslen(dossier) > MAX_PATH - 80) return FALSE;
    wcscat(dossier, L"\\EasyLanguage");
    CreateDirectoryW(dossier, NULL);
    wcscat(dossier, L"\\maj"); /* a part : aucune bibliotheque etrangere a cote de l'installateur */
    CreateDirectoryW(dossier, NULL);
    formater(g_maj_chemin, MAX_PATH, L"%s\\installateur.exe", dossier);
    if (garder_maj(attendue)) return TRUE; /* deja recu la derniere fois */
    formater(page, 200, L"/abiyeenzo/easy-language/releases/download/v%s/" LARGE(INSTALLATEUR), numero);
    DWORD n, ecrit;
    char *d = telecharger(L"github.com", page, MAJ_MAX, &n);
    if (!d) return FALSE;
    HANDLE f = CreateFileW(g_maj_chemin, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    BOOL ok = f != INVALID_HANDLE_VALUE && WriteFile(f, d, n, &ecrit, NULL) && ecrit == n;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    free(d);
    if (!ok) return FALSE;
    if (garder_maj(attendue)) return TRUE;
    DeleteFileW(g_maj_chemin);
    journaliser(L"Mise à jour refusée : le fichier reçu n'est pas celui annoncé.");
    return FALSE;
}

/* maj.json accompagne chaque version. L'API de GitHub dirait la meme chose, mais
   refuse vite les reseaux ou beaucoup de monde partage une adresse. */
static DWORD WINAPI chercher_maj(LPVOID p) {
    BOOL demandee = p != NULL;
    DWORD n;
    char *r = telecharger(L"github.com", L"/abiyeenzo/easy-language/releases/latest/download/maj.json", 65536, &n);
    const char *t = r ? strstr(r, "\"tag_name\"") : NULL;
    int a, b, d, x, y, z;
    if (!t || sscanf(t, "\"tag_name\" : \"v%5d.%5d.%5d\"", &a, &b, &d) != 3 || sscanf(VERSION_EDITEUR, "%d.%d.%d", &x, &y, &z) != 3) {
        if (r) journaliser(L"Mise à jour : annonce illisible.");
        if (demandee) PostMessageW(g_fenetre, WM_MAJ, 2, 0);
    } else if (!(a != x ? a > x : b != y ? b > y : d > z)) {
        journaliser(L"Mise à jour : déjà la dernière version.");
        if (demandee) PostMessageW(g_fenetre, WM_MAJ, 0, 0);
    } else {
        wchar_t *numero = allouer(32 * sizeof(wchar_t));
        formater(numero, 32, L"%d.%d.%d", a, b, d);
        const char *f = strstr(r, "\"name\":\"" INSTALLATEUR "\""), *suivant = f ? strstr(f + 8, "\"name\":") : NULL;
        const char *e = f ? strstr(f, "\"digest\":\"sha256:") : NULL;
        BOOL prete = installee() && e && (!suivant || e < suivant) && strspn(e + 17, "0123456789abcdef") == 64 && preparer_maj(numero, e + 17);
        journaliser(prete ? L"Mise à jour %s prête." : L"Mise à jour %s disponible.", numero);
        if (prete) InterlockedExchange(&g_maj_prete, 1);
        PostMessageW(g_fenetre, WM_MAJ, prete ? 3 : 1, (LPARAM)numero);
    }
    free(r);
    if (!g_maj_prete) InterlockedExchange(&g_maj_cherche, 0);
    return 0;
}

void maj_chercher(BOOL demandee) {
    if (du_store() || InterlockedExchange(&g_maj_cherche, 1)) return;
    CloseHandle(CreateThread(NULL, 0, chercher_maj, demandee ? g_maj_chemin : NULL, 0, NULL));
}

/* L'installateur attend la fin de l'editeur, puis le rouvre si on le lui demande. */
void maj_installer(BOOL relancer, const wchar_t *fichier) {
    if (!g_maj_prete) return;
    wchar_t c[3 * MAX_PATH];
    formater(c, 3 * MAX_PATH, L"\"%s\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /NOCLOSEAPPLICATIONS /attendre=%lu%s", g_maj_chemin, (unsigned long)GetCurrentProcessId(), relancer ? L" /relancer=1" : L"");
    if (relancer && fichier[0]) { size_t k = wcslen(c); formater(c + k, 3 * MAX_PATH - k, L" \"/fichier=%s\"", fichier); }
    STARTUPINFOW si = {.cb = sizeof(si)};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(g_maj_chemin, c, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        journaliser(L"Mise à jour : l'installateur ne démarre pas (code %lu)", (unsigned long)GetLastError());
        return;
    }
    journaliser(L"Mise à jour lancée.");
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

/* ------------------------------------------------------------------ */
/* reglages                                                           */

int reglage_lire(const wchar_t *nom, int defaut) {
    DWORD v, n = sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER, CLE, nom, RRF_RT_REG_DWORD, NULL, &v, &n) == ERROR_SUCCESS ? (int)v : defaut;
}

void reglage_ecrire(const wchar_t *nom, int valeur) {
    DWORD v = (DWORD)valeur;
    RegSetKeyValueW(HKEY_CURRENT_USER, CLE, nom, REG_DWORD, &v, sizeof(v));
}

wchar_t g_recents[RECENTS_MAX][MAX_PATH];
int g_nb_recents;

void recents_charger(void) {
    static wchar_t s[RECENTS_MAX * MAX_PATH + 2];
    DWORD n = sizeof(s);
    g_nb_recents = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, CLE, L"FichiersRecents", RRF_RT_REG_MULTI_SZ, NULL, s, &n) != ERROR_SUCCESS) return;
    for (wchar_t *p = s; *p && g_nb_recents < RECENTS_MAX; p += wcslen(p) + 1) formater(g_recents[g_nb_recents++], MAX_PATH, L"%s", p);
}

static void recents_garder(void) {
    static wchar_t s[RECENTS_MAX * MAX_PATH + 2];
    size_t k = 0;
    for (int i = 0; i < g_nb_recents; i++) {
        wcscpy(s + k, g_recents[i]);
        k += wcslen(g_recents[i]) + 1;
    }
    s[k++] = 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, CLE, L"FichiersRecents", REG_MULTI_SZ, s, (DWORD)(k * sizeof(wchar_t)));
}

void recents_ajouter(const wchar_t *chemin) {
    wchar_t c[MAX_PATH];
    formater(c, MAX_PATH, L"%s", chemin);
    int i = 0;
    while (i < g_nb_recents && _wcsicmp(g_recents[i], c)) i++;
    if (i == g_nb_recents && g_nb_recents < RECENTS_MAX) g_nb_recents++;
    if (i == RECENTS_MAX) i--;
    memmove(g_recents[1], g_recents[0], (size_t)i * sizeof(g_recents[0]));
    wcscpy(g_recents[0], c);
    recents_garder();
}

void recents_effacer(void) { g_nb_recents = 0; recents_garder(); }
