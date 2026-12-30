#include "natifs_web.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "erreur.h"
#include "memoire.h"

int natifs_web_est(const char *nom) {
    static const char *noms[] = {"web_lire", "web_ecouter", "web_attendre", "web_repondre", "web_echapper"};
    for (size_t i = 0; i < sizeof(noms) / sizeof(noms[0]); i++) {
        if (strcmp(nom, noms[i]) == 0) return 1;
    }
    return 0;
}

static void exiger(const char *nom, int recu, int attendu, int ligne) {
    if (recu != attendu) erreur_levee_f(ligne, "'%s' attend %d argument(s), recu %d", nom, attendu, recu);
}

/* Rend un texte inoffensif dans une page HTML. */
static Valeur echapper(Valeur v) {
    char *source = valeur_formater(v);
    size_t taille = strlen(source) * 6 + 1;
    if (taille > memoire_tampon_max()) { free(source); erreur_lever(0, "texte trop long"); }
    char *dehors = memoire_allouer(taille);
    size_t n = 0;
    for (const char *p = source; *p; p++) {
        const char *r = *p == '&' ? "&amp;" : *p == '<' ? "&lt;" : *p == '>' ? "&gt;"
                      : *p == '"' ? "&quot;" : *p == '\'' ? "&#39;" : NULL;
        if (r) { memcpy(dehors + n, r, strlen(r)); n += strlen(r); }
        else dehors[n++] = *p;
    }
    Valeur resultat = valeur_texte_n(dehors, n);
    free(dehors);
    free(source);
    return resultat;
}

#ifdef __EMSCRIPTEN__

Valeur natifs_web_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (strcmp(nom, "web_echapper") == 0) {
        exiger(nom, nb_args, 1, ligne);
        return echapper(args[0]);
    }
    erreur_lever(ligne, "le module web ne fonctionne pas dans la page d'essai : installez Easy Language sur votre ordinateur");
}

#else

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <process.h>
#include <windows.h>
typedef SOCKET Prise;
#define PRISE_INVALIDE INVALID_SOCKET
#define fermer_prise closesocket
#else
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
typedef int Prise;
#define PRISE_INVALIDE (-1)
#define fermer_prise close
#endif

#include "util.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define ENTETES_MAX (16 * 1024)
#define CORPS_MAX (1024 * 1024)

/* ------------------------------------------------------------------ */
/* lecture d'une page : confiee a curl, fourni avec Windows, macOS et  */
/* la plupart des Linux, pour avoir HTTPS sans dependance a compiler   */

static const char *raison_curl(int code) {
    switch (code) {
        case 6: return "site introuvable (adresse mal ecrite, ou pas d'internet ?)";
        case 7: return "le site ne repond pas";
        case 22: return "le site a repondu par une erreur (page absente ou interdite)";
        case 28: return "le site met trop de temps a repondre";
        case 35: case 60: return "la connexion securisee a echoue";
        case 63: return "page trop grande (10 Mo maximum)";
        case 127: return "le programme 'curl' est absent de cet ordinateur";
        default: return "lecture impossible";
    }
}

#define OPTIONS_CURL(x) \
    x("curl"), x("-q"), x("-fsLg"), x("--proto"), x("=http,https"), \
    x("--proto-redir"), x("=http,https"), x("--max-time"), x("30"), \
    x("--max-filesize"), x("10000000"), x("-o")

static Valeur lire_page(Valeur adresse, int ligne) {
    if (adresse.type != V_TEXTE) erreur_lever(ligne, "web.lire() attend une adresse entre guillemets");
    const char *url = adresse.comme.texte;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
        erreur_lever(ligne, "une adresse web commence par http:// ou https://");
    }
    for (const char *p = url; *p; p++) {
        if ((unsigned char)*p <= ' ' || *p == '"' || *p == '\\') erreur_lever(ligne, "adresse web invalide : pas d'espace, de guillemet ni de \\");
    }

    int code;
#ifdef _WIN32
    wchar_t dossier[MAX_PATH], fichier[MAX_PATH], cite[MAX_PATH + 3];
    if (!GetTempPathW(MAX_PATH, dossier) || !GetTempFileNameW(dossier, L"elg", 0, fichier)) {
        erreur_lever(ligne, "impossible de creer un fichier temporaire");
    }
    _snwprintf(cite, MAX_PATH + 3, L"\"%ls\"", fichier);
    wchar_t *url_large = utf8_vers_large(url);
#define LARGE(s) L"" s
    const wchar_t *commande[] = {OPTIONS_CURL(LARGE), cite, url_large, NULL};
    /* Chemin complet : sinon un curl.exe pose a cote du programme serait lance. */
    wchar_t curl[MAX_PATH + 16];
    UINT n_systeme = GetSystemDirectoryW(curl, MAX_PATH);
    intptr_t retour = -1;
    if (n_systeme > 0 && n_systeme < MAX_PATH) {
        wcscat(curl, L"\\curl.exe");
        retour = _wspawnv(_P_WAIT, curl, commande);
    }
    code = retour == -1 ? 127 : (int)retour;
    free(url_large);
    char *chemin = large_vers_utf8(fichier);
#else
    char chemin[] = "/tmp/easylang_XXXXXX";
    int fd = mkstemp(chemin);
    if (fd < 0) erreur_lever(ligne, "impossible de creer un fichier temporaire");
    close(fd);
#define SIMPLE(s) (char *)s
    char *commande[] = {OPTIONS_CURL(SIMPLE), chemin, (char *)url, NULL};
    fflush(NULL);
    pid_t enfant = fork();
    if (enfant == 0) {
        execvp("curl", commande);
        _exit(127);
    }
    int etat = 0;
    pid_t attendu = enfant;
    while (enfant > 0 && (attendu = waitpid(enfant, &etat, 0)) < 0 && errno == EINTR) {}
    code = enfant > 0 && attendu == enfant && WIFEXITED(etat) ? WEXITSTATUS(etat) : 1;
#endif

    size_t taille = 0;
    char *contenu = code == 0 ? lire_fichier_complet(chemin, &taille) : NULL;
#ifdef _WIN32
    _wremove(fichier);
    free(chemin);
#else
    unlink(chemin);
#endif
    if (!contenu) erreur_levee_f(ligne, "%s : %.200s", raison_curl(code), url);
    Valeur v = valeur_texte_n(contenu, taille);
    free(contenu);
    return v;
}

/* ------------------------------------------------------------------ */
/* petit serveur, reserve a l'ordinateur local                         */

static Valeur ecouter(Valeur port, int ligne) {
    double p = valeur_est_nombre(port) ? valeur_comme_reel(port) : 0;
    if (!(p >= 1 && p <= 65535)) erreur_lever(ligne, "le port est un nombre entre 1 et 65535, par exemple 8080");
#ifdef _WIN32
    static int pret = 0;
    WSADATA donnees;
    if (!pret && WSAStartup(MAKEWORD(2, 2), &donnees) == 0) pret = 1;
#endif
    Prise s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == PRISE_INVALIDE) erreur_lever(ligne, "impossible d'ouvrir le reseau");
#ifndef _WIN32
    int oui = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &oui, sizeof(oui));
#endif
    struct sockaddr_in ici;
    memset(&ici, 0, sizeof(ici));
    ici.sin_family = AF_INET;
    ici.sin_port = htons((uint16_t)p);
    ici.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&ici, sizeof(ici)) != 0 || listen(s, 16) != 0) {
        fermer_prise(s);
        erreur_levee_f(ligne, "le port %d est deja pris ou interdit : essayez un autre nombre, par exemple %d",
                       (int)p, p < 1024 ? 8080 : p < 65535 ? (int)p + 1 : 8080);
    }
    return valeur_entier((int64_t)s);
}

static int hexa(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static Valeur decoder(const char *s, size_t n, int plus_est_espace) {
    char *d = memoire_allouer(n + 1);
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c == '%' && i + 2 < n && hexa(s[i + 1]) >= 0 && hexa(s[i + 2]) >= 0) {
            c = (char)(hexa(s[i + 1]) * 16 + hexa(s[i + 2]));
            i += 2;
        } else if (c == '+' && plus_est_espace) {
            c = ' ';
        }
        d[k++] = c ? c : '?';
    }
    Valeur v = valeur_texte_n(d, k);
    free(d);
    return v;
}

static void lire_parametres(Dico *d, const char *s, size_t n) {
    const char *fin = s + n;
    while (s < fin) {
        const char *bout = memchr(s, '&', (size_t)(fin - s));
        if (!bout) bout = fin;
        const char *egal = memchr(s, '=', (size_t)(bout - s));
        const char *fin_nom = egal ? egal : bout;
        if (fin_nom > s) {
            Valeur v = egal ? decoder(egal + 1, (size_t)(bout - egal - 1), 1) : valeur_texte("");
            dico_definir(d, decoder(s, (size_t)(fin_nom - s), 1), v);
        }
        s = bout + 1;
    }
}

static int envoyer_tout(Prise s, const char *donnees, size_t n) {
    while (n > 0) {
        int morceau = n > 65536 ? 65536 : (int)n;
        long envoye = send(s, donnees, morceau, MSG_NOSIGNAL);
        if (envoye <= 0) return 0;
        donnees += envoye;
        n -= (size_t)envoye;
    }
    return 1;
}

static void repondre(Prise s, int code, const char *corps, size_t taille) {
    const char *raison = code == 200 ? "OK" : code == 404 ? "Not Found" : code == 400 ? "Bad Request" : code == 403 ? "Forbidden" : "Internal Server Error";
    char entetes[400];
    int n = snprintf(entetes, sizeof(entetes),
                     "HTTP/1.1 %d %s\r\nContent-Type: text/html; charset=utf-8\r\n"
                     "X-Content-Type-Options: nosniff\r\nX-Frame-Options: SAMEORIGIN\r\nContent-Length: %llu\r\nConnection: close\r\n\r\n",
                     code, raison, (unsigned long long)taille);
    if (envoyer_tout(s, entetes, (size_t)n)) envoyer_tout(s, corps, taille);
    fermer_prise(s);
}

/* Valeur d'un en-tete, jusqu'a la fin de sa ligne ; NULL s'il est absent. */
static const char *entete(const char *entetes, const char *nom, size_t *taille) {
    for (const char *p = strstr(entetes, "\r\n"); p; p = strstr(p + 2, "\r\n")) {
        size_t i = 0;
        while (nom[i] && p[2 + i] && (p[2 + i] | 0x20) == (nom[i] | 0x20)) i++;
        if (nom[i]) continue;
        const char *valeur = p + 2 + i;
        while (*valeur == ' ' || *valeur == '\t') valeur++;
        *taille = strcspn(valeur, "\r\n");
        while (*taille && (valeur[*taille - 1] == ' ' || valeur[*taille - 1] == '\t')) --*taille;
        return valeur;
    }
    return NULL;
}

static int hote_local(const char *hote, size_t n) {
    static const char *noms[] = {"localhost", "127.0.0.1"};
    for (size_t i = 0; i < 2; i++) {
        size_t k = 0;
        while (k < n && noms[i][k] && (hote[k] | 0x20) == (noms[i][k] | 0x20)) k++;
        if (noms[i][k]) continue;
        if (k == n) return 1;
        if (hote[k++] != ':') continue;
        while (k < n && hote[k] >= '0' && hote[k] <= '9') k++;
        if (k == n) return 1;
    }
    return 0;
}

/* N'ecouter que sur 127.0.0.1 ne suffit pas : une page web ouverte dans le
   navigateur peut viser cette adresse, en faisant pointer son propre nom de
   domaine dessus (Host), en y envoyant un formulaire (Origin) ou en y chargeant
   une adresse avec des reponses toutes pretes (Sec-Fetch, Referer). Un simple
   lien vers une page reste permis. */
static int visite_locale(const char *entetes) {
    size_t n;
    const char *hote = entete(entetes, "host:", &n);
    if (hote && !hote_local(hote, n)) return 0;
    if (strncmp(entetes, "GET ", 4) == 0 || strncmp(entetes, "HEAD ", 5) == 0) {
        int reponses = memchr(entetes, '?', strcspn(entetes, "\r\n")) != NULL;
        const char *site = entete(entetes, "sec-fetch-site:", &n);
        if (site) {
            if (n != 10 || strncmp(site, "cross-site", 10) != 0) return 1;
            const char *mode = entete(entetes, "sec-fetch-mode:", &n);
            return !reponses && mode && n == 8 && strncmp(mode, "navigate", 8) == 0;
        }
        const char *depuis = entete(entetes, "referer:", &n);
        if (!reponses || !depuis) return 1;
        return n > 7 && strncmp(depuis, "http://", 7) == 0 && hote_local(depuis + 7, strcspn(depuis + 7, "/?#\r\n"));
    }
    const char *origine = entete(entetes, "origin:", &n);
    return !origine || (n > 7 && strncmp(origine, "http://", 7) == 0 && hote_local(origine + 7, n - 7));
}

/* Une visite sous forme de dictionnaire, ou rien si elle est illisible. */
static Valeur attendre(Valeur serveur, int ligne) {
    if (serveur.type != V_ENTIER) erreur_lever(ligne, "web_attendre() attend le resultat de web_ecouter()");
    fflush(stdout);
    Prise s = accept((Prise)serveur.comme.entier, NULL, NULL);
    if (s == PRISE_INVALIDE) return valeur_rien();
#ifdef _WIN32
    DWORD delai = 5000;
#else
    struct timeval delai = {5, 0};
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&delai, sizeof(delai));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&delai, sizeof(delai));

    char *tampon = memoire_allouer(ENTETES_MAX + CORPS_MAX + 1);
    size_t lu = 0, attendu = 0;
    time_t limite = time(NULL) + 10; /* un visiteur trop lent bloquerait les autres */
    char *corps = NULL;
    tampon[0] = '\0';
    while (!corps || lu < attendu) {
        size_t place = (corps ? attendu : ENTETES_MAX) - lu;
        long n = place ? recv(s, tampon + lu, (int)place, 0) : 0;
        if (n <= 0 || time(NULL) > limite) break;
        lu += (size_t)n;
        tampon[lu] = '\0';
        if (!corps && (corps = strstr(tampon, "\r\n\r\n")) != NULL) {
            corps[2] = '\0';
            size_t n_valeur;
            const char *valeur = entete(tampon, "content-length:", &n_valeur);
            long taille = valeur ? strtol(valeur, NULL, 10) : 0;
            corps += 4;
            if (taille < 0 || taille > CORPS_MAX) { corps = NULL; break; }
            attendu = (size_t)(corps - tampon) + (size_t)taille;
        }
    }

    char *espace = corps && lu >= attendu ? strchr(tampon, ' ') : NULL;
    char *cible = espace ? espace + 1 : NULL;
    char *fin = cible && *cible == '/' ? strpbrk(cible, " \r\n") : NULL;
    if (!fin || *fin != ' ') {
        static const char message[] = "Demande incomprise.";
        repondre(s, 400, message, sizeof(message) - 1);
        free(tampon);
        return valeur_rien();
    }

    if (!visite_locale(tampon)) {
        static const char message[] = "Visite refusee : ce site ne repond qu'a http://localhost, depuis cet ordinateur.";
        repondre(s, 403, message, sizeof(message) - 1);
        free(tampon);
        return valeur_rien();
    }

    Valeur visite = valeur_dico_vide(), parametres = valeur_dico_vide();
    Dico *d = visite.comme.dico;
    char *question = memchr(cible, '?', (size_t)(fin - cible));
    dico_definir(d, valeur_texte("methode"), valeur_texte_n(tampon, (size_t)(espace - tampon)));
    dico_definir(d, valeur_texte("chemin"), decoder(cible, (size_t)((question ? question : fin) - cible), 0));
    if (question) lire_parametres(parametres.comme.dico, question + 1, (size_t)(fin - question - 1));
    lire_parametres(parametres.comme.dico, corps, attendu - (size_t)(corps - tampon));
    dico_definir(d, valeur_texte("parametres"), parametres);
    dico_definir(d, valeur_texte("connexion"), valeur_entier((int64_t)s));
    free(tampon);
    return visite;
}

Valeur natifs_web_appeler(const char *nom, Valeur *args, int nb_args, int ligne) {
    if (strcmp(nom, "web_echapper") == 0) {
        exiger(nom, nb_args, 1, ligne);
        return echapper(args[0]);
    }
    if (strcmp(nom, "web_lire") == 0) {
        exiger(nom, nb_args, 1, ligne);
        return lire_page(args[0], ligne);
    }
    if (strcmp(nom, "web_ecouter") == 0) {
        exiger(nom, nb_args, 1, ligne);
        return ecouter(args[0], ligne);
    }
    if (strcmp(nom, "web_attendre") == 0) {
        exiger(nom, nb_args, 1, ligne);
        return attendre(args[0], ligne);
    }
    if (strcmp(nom, "web_repondre") == 0) {
        exiger(nom, nb_args, 3, ligne);
        if (args[0].type != V_ENTIER || args[1].type != V_ENTIER) erreur_lever(ligne, "web_repondre() attend une connexion, un code et un texte");
        char *corps = valeur_formater(args[2]);
        repondre((Prise)args[0].comme.entier, (int)args[1].comme.entier, corps, strlen(corps));
        free(corps);
    }
    return valeur_rien();
}

#endif
