CC = gcc
CFLAGS = -pthread -O3 -Wall -Wextra -std=gnu11 -fstack-protector-strong -D_FORTIFY_SOURCE=2
LDFLAGS = -lm

SRC_COMMUNS = lexer.c analyseur.c valeur.c memoire.c environnement.c symbole.c utf8.c \
              erreur.c interpreteur.c util.c paquet.c machine.c conseil.c \
              natifs_math.c natifs_os.c natifs_reseau.c natifs_gui.c \
              natifs_texte.c natifs_temps.c natifs_web.c natifs_json.c natifs_dessin.c ecran.c png.c natifs_son.c sortie_son.c installer.c bibliotheque_index.c

WINCC = x86_64-w64-mingw32-gcc
WINDRES = x86_64-w64-mingw32-windres

# natifs_reseau.c (Winsock), natifs_gui.c (MessageBoxW) et util.c
# (CommandLineToArgvW) ont besoin de ces
# bibliotheques systeme uniquement sous Windows ; rien de supplementaire
# n'est requis sous Linux (sockets POSIX et repli console dans la libc).
# --stack : meme taille de pile que celle demandee sous Linux (erreur.c).
WINLIBS = -static -lws2_32 -luser32 -lgdi32 -lshell32 -Wl,--stack,67108864

.PHONY: all clean windows linux navigateur tests

all: linux

linux: easylang easy_debogueur

easylang: main.c $(SRC_COMMUNS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

easy_debogueur: debogueur_main.c debogueur.c $(SRC_COMMUNS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

# L'editeur utilise l'API Win32 directement: uniquement compilable pour Windows.
# Les trois executables embarquent chacun le logo (packaging/icone.ico) et des
# metadonnees d'auteur (societe, copyright) via leur propre ressource .rc,
# visibles dans l'Explorateur (icone) et l'onglet Details des proprietes du
# fichier (auteur/copyright).
windows: easylang.exe easy_debogueur.exe easy_editeur.exe

ressources_interpreteur.o: ressources_interpreteur.rc ressources.h ../packaging/icone.ico
	$(WINDRES) -o $@ ressources_interpreteur.rc

ressources_debogueur.o: ressources_debogueur.rc ressources.h ../packaging/icone.ico
	$(WINDRES) -o $@ ressources_debogueur.rc

ressources_editeur.o: ressources_editeur.rc editeur.manifest ressources.h ../packaging/icone.ico
	$(WINDRES) -o $@ ressources_editeur.rc

easylang.exe: main.c $(SRC_COMMUNS) ressources_interpreteur.o
	$(WINCC) $(CFLAGS) -o $@ main.c $(SRC_COMMUNS) ressources_interpreteur.o $(LDFLAGS) $(WINLIBS)

easy_debogueur.exe: debogueur_main.c debogueur.c $(SRC_COMMUNS) ressources_debogueur.o
	$(WINCC) $(CFLAGS) -o $@ debogueur_main.c debogueur.c $(SRC_COMMUNS) ressources_debogueur.o $(LDFLAGS) $(WINLIBS)

SRC_EDITEUR = editeur.c editeur_dessin.c editeur_systeme.c texte.c

easy_editeur.exe: $(SRC_EDITEUR) editeur.h texte.h ressources_editeur.o
	$(WINCC) $(CFLAGS) -municode -mwindows -o $@ $(SRC_EDITEUR) ressources_editeur.o -static -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lkernel32 -lwinhttp -lshell32 -ladvapi32 -ldwmapi -lole32

# Editeur qui se croit ancien, pour essayer la mise a jour (packaging/essai_maj.ps1)
easy_editeur_ancien.exe: $(SRC_EDITEUR) editeur.h texte.h ressources_editeur.o
	$(WINCC) $(CFLAGS) -DVERSION_EDITEUR='"0.0.1"' -municode -mwindows -o $@ $(SRC_EDITEUR) ressources_editeur.o -static -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lkernel32 -lwinhttp -lshell32 -ladvapi32 -ldwmapi -lole32

# Version navigateur (site/essayer), avec Emscripten : le resultat est
# versionne, a regenerer quand l'interpreteur ou la bibliotheque change.
navigateur: main.c $(SRC_COMMUNS)
	emcc -O3 -std=gnu11 -o ../site/essayer/easylang.js $^ \
		-sMODULARIZE -sEXPORT_NAME=EasyLang -sENVIRONMENT=worker,node \
		-sEXPORTED_RUNTIME_METHODS=FS,callMain -sEXIT_RUNTIME -sINVOKE_RUN=0 \
		-sALLOW_MEMORY_GROWTH -sSTACK_SIZE=4MB -sSUPPORT_LONGJMP=wasm \
		--embed-file ../bibliotheque@/bibliotheque

tests: easylang easy_debogueur
	$(CC) $(CFLAGS) -Wno-unused-result -o tests/executer_tests tests/test_interpreteur.c tests/test_debogueur.c tests/test_natifs.c tests/test_texte_temps.c tests/test_import_systeme.c tests/test_langage.c tests/aide.c
	cd tests && ./executer_tests
	$(CC) $(CFLAGS) -o tests/test_texte tests/test_texte.c texte.c
	tests/test_texte
	tests/verifier_guide.sh
	tests/verifier_programmes.sh

clean:
	rm -f easylang easylang.exe easy_debogueur easy_debogueur.exe easy_editeur.exe *.o
	rm -f tests/executer_tests
