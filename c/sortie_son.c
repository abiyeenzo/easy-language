/* Melange les sons et les envoie a la carte son : waveOut sous Windows, ALSA
   sous Linux, la page web dans le navigateur. Sans carte son, le temps passe
   de la meme facon, en silence. */
#include "sortie_son.h"

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <unistd.h>

static double g_fin_notes, g_fin;

EM_JS(void, envoyer_son, (const int16_t *e, size_t nb, int boucle), {
    if (typeof postMessage !== 'function') return;
    const o = HEAP16.slice(e >> 1, (e >> 1) + nb);
    postMessage({ son: o.buffer, boucle }, [o.buffer]);
});
EM_JS(void, envoyer_note, (double frequence, double duree), {
    if (typeof postMessage === 'function') postMessage({ note: frequence, duree });
});
EM_JS(void, envoyer_volume, (double volume), {
    if (typeof postMessage === 'function') postMessage({ volume });
});
EM_JS(void, envoyer_silence, (void), {
    if (typeof postMessage === 'function') postMessage({ silence: 1 });
});

void sortie_son_jouer(const int16_t *e, size_t nb, int boucle) {
    double fin = emscripten_get_now() + (double)nb * 1000 / SON_FREQUENCE;
    if (!boucle && fin > g_fin) g_fin = fin;
    envoyer_son(e, nb, boucle);
}
int sortie_son_note(double frequence, size_t nb) {
    double maintenant = emscripten_get_now();
    if (g_fin_notes < maintenant) g_fin_notes = maintenant;
    if (g_fin_notes > maintenant + 600000) return 0;
    g_fin_notes += (double)nb * 1000 / SON_FREQUENCE;
    if (g_fin_notes > g_fin) g_fin = g_fin_notes;
    envoyer_note(frequence, (double)nb / SON_FREQUENCE);
    return 1;
}
void sortie_son_volume(double volume) { envoyer_volume(volume); }
void sortie_son_arreter(void) { g_fin = g_fin_notes = 0; envoyer_silence(); }
void sortie_son_attendre(void) {
    double reste = g_fin - emscripten_get_now();
    if (reste > 0) usleep((useconds_t)(reste * 1000));
}

#else

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
static CRITICAL_SECTION g_verrou;
static void verrou_creer(void) { InitializeCriticalSection(&g_verrou); }
static void verrouiller(void) { EnterCriticalSection(&g_verrou); }
static void deverrouiller(void) { LeaveCriticalSection(&g_verrou); }
static void pause_ms(int ms) { Sleep((DWORD)ms); }
#else
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
static pthread_mutex_t g_verrou = PTHREAD_MUTEX_INITIALIZER;
static void verrou_creer(void) {}
static void verrouiller(void) { pthread_mutex_lock(&g_verrou); }
static void deverrouiller(void) { pthread_mutex_unlock(&g_verrou); }
static void pause_ms(int ms) { nanosleep(&(struct timespec){ms / 1000, ms % 1000 * 1000000L}, NULL); }
#endif

#define PI 3.14159265358979323846
#define VOIX_MAX 32
#define NOTES_MAX 4096
#define PAQUET 882 /* 20 ms */
#define PAQUETS_AVANCE 3

typedef struct { const int16_t *echantillons; size_t nb, position; int boucle; } Voix;
typedef struct { double frequence; size_t nb; } Note;

static Voix g_voix[VOIX_MAX];
static Note g_notes[NOTES_MAX];
static int g_premiere, g_nb_notes, g_demarre;
static size_t g_position;
static double g_phase, g_volume = 1;
static atomic_int g_quitter;
static unsigned g_melanges;

static double note_suivante(void) {
    while (g_nb_notes > 0 && g_position >= g_notes[g_premiere].nb) {
        g_premiere = (g_premiere + 1) % NOTES_MAX;
        g_nb_notes--;
        g_position = 0;
        g_phase = 0;
    }
    if (g_nb_notes == 0) return 0;
    Note *n = &g_notes[g_premiere];
    double t = (double)g_position / SON_FREQUENCE, reste = (double)(n->nb - g_position) / SON_FREQUENCE;
    g_position++;
    if (n->frequence <= 0) return 0;
    g_phase = fmod(g_phase + n->frequence / SON_FREQUENCE, 1);
    double onde = sin(2 * PI * g_phase) + 0.35 * sin(4 * PI * g_phase) + 0.12 * sin(6 * PI * g_phase);
    /* debut et fin adoucis, sinon chaque note claque */
    return onde * 0.3 * fmin(1, t / 0.008) * fmin(1, reste / 0.03) * (0.4 + 0.6 * exp(-3 * t));
}

static void melanger(int16_t *sortie) {
    verrouiller();
    g_melanges++;
    for (int i = 0; i < PAQUET; i++) {
        double s = note_suivante() * 32767;
        for (int v = 0; v < VOIX_MAX; v++) {
            Voix *x = &g_voix[v];
            if (!x->echantillons) continue;
            s += x->echantillons[x->position++] * 0.6;
            if (x->position >= x->nb) {
                x->position = 0;
                if (!x->boucle) x->echantillons = NULL;
            }
        }
        s *= g_volume;
        sortie[i] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
    }
    deverrouiller();
}

static void jouer_en_silence(void) {
    int16_t paquet[PAQUET];
    while (!g_quitter) {
        melanger(paquet);
        pause_ms(20);
    }
}

#ifdef _WIN32
static HANDLE g_fil;

/* Meme precaution que dans ecran.c : winmm.dll ne vient que de Windows. */
static DWORD WINAPI fil_son(void *rien) {
    (void)rien;
    HMODULE m = LoadLibraryExW(L"winmm.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HANDLE libre = CreateEventW(NULL, FALSE, FALSE, NULL);
#define PRENDRE(nom) __typeof__(&nom) p_##nom = m ? (__typeof__(&nom))(void *)GetProcAddress(m, #nom) : NULL
    PRENDRE(waveOutOpen);
    PRENDRE(waveOutPrepareHeader);
    PRENDRE(waveOutUnprepareHeader);
    PRENDRE(waveOutWrite);
    PRENDRE(waveOutReset);
    PRENDRE(waveOutClose);
#undef PRENDRE
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, SON_FREQUENCE, SON_FREQUENCE * 2, 2, 16, 0};
    HWAVEOUT carte;
    if (!libre || !p_waveOutOpen || !p_waveOutPrepareHeader || !p_waveOutUnprepareHeader || !p_waveOutWrite || !p_waveOutReset || !p_waveOutClose ||
        p_waveOutOpen(&carte, WAVE_MAPPER, &format, (DWORD_PTR)libre, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        jouer_en_silence();
        return 0;
    }
    static int16_t paquets[PAQUETS_AVANCE + 1][PAQUET];
    WAVEHDR entetes[PAQUETS_AVANCE + 1] = {0};
    int perdue = 0;
    for (int i = 0; i <= PAQUETS_AVANCE; i++) {
        entetes[i].lpData = (LPSTR)paquets[i];
        entetes[i].dwBufferLength = sizeof(paquets[i]);
        p_waveOutPrepareHeader(carte, &entetes[i], sizeof(WAVEHDR));
        entetes[i].dwFlags |= WHDR_DONE;
    }
    while (!g_quitter && !perdue) {
        for (int i = 0; i <= PAQUETS_AVANCE && !perdue; i++) {
            if (!(entetes[i].dwFlags & WHDR_DONE)) continue;
            entetes[i].dwFlags &= ~(DWORD)WHDR_DONE;
            melanger(paquets[i]);
            perdue = p_waveOutWrite(carte, &entetes[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR;
        }
        WaitForSingleObject(libre, 100);
    }
    p_waveOutReset(carte);
    for (int i = 0; i <= PAQUETS_AVANCE; i++) p_waveOutUnprepareHeader(carte, &entetes[i], sizeof(WAVEHDR));
    p_waveOutClose(carte);
    if (perdue) jouer_en_silence();
    return 0;
}

static void fermer(void) {
    g_quitter = 1;
    WaitForSingleObject(g_fil, 1000);
}

static int demarrer_fil(void) {
    g_fil = CreateThread(NULL, 0, fil_son, NULL, 0, NULL);
    return g_fil != NULL;
}
#else
static pthread_t g_fil;

static void taire(const char *f, int l, const char *fn, int e, const char *m, ...) { (void)f; (void)l; (void)fn; (void)e; (void)m; }

static void *fil_son(void *rien) {
    (void)rien;
    void *b = dlopen("libasound.so.2", RTLD_NOW);
    int (*ouvrir)(void **, const char *, int, int) = NULL;
    int (*regler)(void *, int, int, unsigned, unsigned, int, unsigned) = NULL;
    long (*ecrire)(void *, const void *, unsigned long) = NULL;
    int (*reprendre)(void *, int, int) = NULL;
    int (*pret)(void *, int) = NULL;
    int (*clore)(void *) = NULL;
    int (*erreurs)(void *) = NULL;
    if (b) {
        *(void **)&ouvrir = dlsym(b, "snd_pcm_open");
        *(void **)&regler = dlsym(b, "snd_pcm_set_params");
        *(void **)&ecrire = dlsym(b, "snd_pcm_writei");
        *(void **)&reprendre = dlsym(b, "snd_pcm_recover");
        *(void **)&pret = dlsym(b, "snd_pcm_wait");
        *(void **)&clore = dlsym(b, "snd_pcm_close");
        *(void **)&erreurs = dlsym(b, "snd_lib_error_set_handler");
    }
    void *carte = NULL;
    if (erreurs) erreurs((void *)taire);
    /* sortie, sans blocage ; puis 16 bits, entrelace, une voie */
    if (!ouvrir || !regler || !ecrire || !reprendre || !pret || !clore || ouvrir(&carte, "default", 0, 1) < 0) {
        jouer_en_silence();
        return NULL;
    }
    int perdue = regler(carte, 2, 3, 1, SON_FREQUENCE, 1, PAQUETS_AVANCE * 20000) < 0;
    int16_t paquet[PAQUET];
    while (!g_quitter && !perdue) {
        melanger(paquet);
        for (long fait = 0; fait < PAQUET && !g_quitter && !perdue;) {
            long n = ecrire(carte, paquet + fait, (unsigned long)(PAQUET - fait));
            if (n >= 0) fait += n;
            else if (n == -11 /* EAGAIN */) pret(carte, 100);
            else perdue = reprendre(carte, (int)n, 1) < 0;
        }
    }
    clore(carte);
    if (perdue) jouer_en_silence();
    return NULL;
}

static void fermer(void) {
    g_quitter = 1;
    pthread_join(g_fil, NULL);
}

static int demarrer_fil(void) { return pthread_create(&g_fil, NULL, fil_son, NULL) == 0; }
#endif

static int demarrer(void) {
    if (g_demarre) return g_demarre > 0;
    verrou_creer();
    g_demarre = demarrer_fil() ? 1 : -1;
    if (g_demarre > 0) atexit(fermer);
    return g_demarre > 0;
}

void sortie_son_jouer(const int16_t *echantillons, size_t nb, int boucle) {
    if (nb == 0 || !demarrer()) return;
    verrouiller();
    int choix = -1;
    for (int v = 0; v < VOIX_MAX && choix < 0; v++) if (!g_voix[v].echantillons) choix = v;
    if (choix >= 0) g_voix[choix] = (Voix){echantillons, nb, 0, boucle};
    deverrouiller();
}

int sortie_son_note(double frequence, size_t nb) {
    if (nb == 0 || !demarrer()) return 1;
    verrouiller();
    int place = g_nb_notes < NOTES_MAX;
    if (place) g_notes[(g_premiere + g_nb_notes++) % NOTES_MAX] = (Note){frequence, nb};
    deverrouiller();
    return place;
}

void sortie_son_volume(double volume) {
    if (!demarrer()) return;
    verrouiller();
    g_volume = volume;
    deverrouiller();
}

void sortie_son_arreter(void) {
    if (g_demarre <= 0) return;
    verrouiller();
    for (int v = 0; v < VOIX_MAX; v++) g_voix[v].echantillons = NULL;
    g_nb_notes = 0;
    g_position = 0;
    g_phase = 0;
    deverrouiller();
}

void sortie_son_attendre(void) {
    if (g_demarre <= 0) return;
    int occupe = 1, entendu = 0, bloque = 0;
    unsigned vus = 0;
    while (occupe && bloque < 600) { /* 3 s sans avancer : carte son bloquee */
        verrouiller();
        bloque = g_melanges == vus ? bloque + 1 : 0;
        vus = g_melanges;
        occupe = g_nb_notes > 0;
        for (int v = 0; v < VOIX_MAX; v++) if (g_voix[v].echantillons && !g_voix[v].boucle) occupe = 1;
        deverrouiller();
        entendu |= occupe;
        if (occupe) pause_ms(5);
    }
    if (entendu) pause_ms(PAQUETS_AVANCE * 20 + 20); /* ce qui est deja chez la carte son */
}
#endif
