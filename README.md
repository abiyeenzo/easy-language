# Easy Language

Un langage de programmation interprété en français, avec des fichiers `.elg`.
Interpréteur écrit en C pur (`c/`, aucune dépendance externe), avec des
points chauds en assembleur x86-64 inline pour l'arithmétique entière.

Ce README est pour les développeurs. Pour un guide simple destiné aux
utilisateurs de l'éditeur/interpréteur installé, voir
[`GUIDE_UTILISATEUR.md`](GUIDE_UTILISATEUR.md). Historique des versions :
[`CHANGELOG.md`](CHANGELOG.md).

Pas de point-virgule, pas de virgule, pas d'accolade : les blocs sont
délimités par indentation (comme en Python), après un `:`.

Sous Windows, Easy Language s'installe depuis le
[Microsoft Store](https://apps.microsoft.com/detail/9PKF92TKK0R7) ou avec
l'installateur de la [dernière version](https://github.com/abiyeenzo/easy-language/releases/latest).

## Compilation

```
cd c
make linux     # easylang, easy_debogueur (pour developper/tester ici)
make windows   # + easy_editeur.exe, via cross-compilation mingw-w64
make navigateur  # site/essayer, avec Emscripten (emcc dans le PATH)
```

Voir [`packaging/README.md`](packaging/README.md) pour la CI et le detail
de la cross-compilation.

## Tests

```
cd c
make tests
```

Suite de tests maison (`c/tests/`, aucune dependance externe) : pilote le
binaire `easylang`/`easy_debogueur` compile comme boite noire (le
plus simple pour couvrir aussi les cas d'erreur, qui font `exit(1)`).
351 verifications : variables, boucles, fonctions, fermetures, listes,
dictionnaires, erreurs, entree standard, console, debogueur, bibliotheque
standard (y compris un aller-retour TCP et un petit site reels).

`tests/verifier_guide.sh`, lance par `make tests`, execute en plus chaque
exemple de `GUIDE_UTILISATEUR.md` et le compare au resultat annonce. Il faut
`curl` pour les tests du module `web`.

## Utilisation

```
c/easylang exemples/bonjour.elg
c/easylang --console           # console interactive
c/easylang --version
c/easylang --aide              # usage, ou lancé sans argument
c/easylang --aide modules      # modules de la bibliotheque standard disponibles
c/easylang --protege jeu.elg   # sans fichiers ni Internet, 512 Mo au plus
c/easylang construire jeu.elg  # programme autonome (jeu.exe sous Windows)
c/easylang installer [nom]     # modules du dossier modules/ de ce depot
```

## Editeur et debogueur

```
c/easy_debogueur programme.elg [lignes_arret...]   # debogueur en ligne de commande
```
Commandes du debogueur : `n` (suivant), `c` (continuer), `ba <ligne>` /
`br <ligne>` (ajouter/retirer un point d'arret), `v` (variables),
`p <nom>` (une variable), `q` (quitter).

L'éditeur graphique (`c/easy_editeur.exe`) est écrit en Win32 C pur, sans
bibliothèque : une seule fenêtre, dessinée en GDI. Il lance `easylang.exe` et
`easy_debogueur.exe`, qui doivent être dans le même dossier.

- **Écrire** : suggestions pendant la frappe (Tab pour accepter), rappel des
  arguments d'une fonction, parenthèses et guillemets fermés tout seuls.
- **Corriger** : les fautes sont soulignées sans lancer le programme, et
  Alt+Entrée applique la correction proposée. F8 va à la faute suivante.
- **Lancer** : F5, Maj+F5 pour arrêter. Le panneau du bas montre le résultat
  et envoie les réponses à `demande`.
- **Déboguer** : un clic à gauche du numéro de ligne (ou F9) pose un point
  d'arrêt, F6 démarre, F10 avance d'une ligne, F7 continue. Les variables
  s'affichent dans le panneau du bas.
- **Créer un .exe** : Ctrl+Maj+B, l'équivalent de `easylang construire`.
- **Se déplacer** : onglets, fichiers du dossier, fonctions du programme,
  Ctrl+F pour rechercher, Ctrl+H pour remplacer, Ctrl+Maj+P pour toutes les
  commandes.
- **Affichage** : thème sombre ou clair, taille du texte (Ctrl + et Ctrl -).

| Fichier | Rôle |
|---|---|
| `c/editeur.c` | fenêtre, commandes, clavier et souris |
| `c/editeur_dessin.c` | thèmes, polices, formes |
| `c/editeur_systeme.c` | fichiers, processus, réglages, journal |
| `c/texte.c` | texte, couleurs, suggestions (testé aussi sous Linux) |

L'éditeur demande à GitHub, au démarrage, s'il existe une nouvelle version, et
propose d'ouvrir la page de téléchargement. Il ne télécharge et n'exécute rien
seul. `packaging/essai_editeur.ps1` le pilote au clavier sous Windows à chaque
envoi sur `main`.

**Journal (logs).** L'éditeur n'a pas de console visible : les erreurs
(échec d'ouverture/enregistrement, échec de lancement) et un
gestionnaire de plantage (exceptions non gérées, code + adresse) sont
consignés, horodatés, dans `%APPDATA%\EasyLanguage\editeur.log`,
accessible depuis Aide > Voir le journal. Utile pour diagnostiquer un
problème à distance sans accès à la machine.

Il ne se compile que pour Windows.

Les trois `.exe` embarquent le logo du langage (`packaging/icone.ico`,
compilé via `c/ressources.rc`). Le script `packaging/associer_fichiers.ps1`
(ou son wrapper `.bat`, à double-cliquer) associe l'extension `.elg` à ce
logo et à l'éditeur pour l'utilisateur courant, sans droit administrateur.

## Module web

`web.lire(adresse)` passe par `curl` (present d'origine sur Windows 10 et
suivants), ce qui donne HTTPS sans dependance a compiler. `web.servir(port
page)` ecoute uniquement sur `127.0.0.1`, traite une visite a la fois et
limite les demandes a 1 Mo : c'est un outil d'apprentissage et d'usage
local, pas un serveur a exposer sur internet. Exemples dans `exemples/web`.

## Version navigateur

`site/essayer` execute l'interpreteur compile en WebAssembly dans un Web
Worker. `easylang.js` et `easylang.wasm` sont versionnes : relancer `make
navigateur` apres un changement de l'interpreteur ou de `bibliotheque/`.
Modules sans effet dans le navigateur : `web`, `reseau`, fenetres de `gui`.

## Site

`python3 site/construire.py` fabrique dans `_site/` le site de presentation + telechargement (liens
vers `github.com/abiyeenzo/easy-language`). Voir
`.github/workflows/pages.yml` pour le publier automatiquement via GitHub
Pages une fois le depot pousse.

## Syntaxe

### Variables

```
soit x = 5
soit nom = "Alice"
x = x + 1          # réaffectation (sans 'soit')
```

### Affichage et entrée

```
affiche "Bonjour" nom "tu as" age "ans"
demande(age, "Ton age : ")
```
`demande` convertit automatiquement en nombre si possible, sinon garde du texte.
La forme sans parentheses (`demande age "Ton age : "`) reste acceptee.

### Conditions

```
si age >= 18 alors:
    affiche "majeur"
sinon si age >= 13 alors:
    affiche "ado"
sinon:
    affiche "enfant"
```

### Boucles

```
tantque i <= 5 alors:
    affiche i
    i = i + 1

pour i de 1 jusqua 10 alors:
    affiche i

pour i de 10 jusqua 0 pas -2 alors:
    affiche i
```
`arrete` sort de la boucle, `continue` passe au tour suivant.

### Fonctions

```
fonction carre(x):
    retourne x * x

affiche carre(5)
```
Les arguments multiples sont séparés par des espaces, pas des virgules :
`addition(1 2 3)`.

### Listes / tableaux

Pas de virgule : les éléments sont séparés par des espaces, entre crochets.

```
soit fruits = ["pomme", "banane", "cerise"]
affiche fruits[0]
fruits[1] = "mangue"

ajoute(fruits "kiwi")
soit x = retire(fruits 0)      # retire et retourne l'element a cet index
affiche contient(fruits "kiwi")

pour chaque fruit dans fruits alors:
    affiche fruit

soit matrice = [[1, 2], [3, 4]]
affiche matrice[1][0]
```

Une liste littérale ne peut pas être indexée directement (`[1 2][0]` est
invalide, à cause de l'ambiguïté avec une liste de listes adjacente sans
virgule) : passez par une variable d'abord.

### Types et opérateurs

- Nombres : `5`, `3.14`
- Texte : `"bonjour"`
- Booléens : `vrai`, `faux`
- Rien : `rien`
- Dictionnaires : `{"a": 1, "b": 2}`
- Texte à trous : `f"Bonjour {nom}"`
- Listes : `[1, 2, 3]` (la virgule est optionnelle : `[1 2 3]` marche aussi)
- Arithmétique : `+ - * / %` (le `+` concatène aussi textes et listes)
- Comparaison : `== != < > <= >=`
- Logique : `et`, `ou`, `non`
- Fonctions natives : `longueur(x)`, `nombre(x)`, `entier(x)`, `texte(x)`,
  `ajoute(liste valeur)`, `retire(liste index)`, `contient(liste valeur)`,
  `cles(dico)`, `valeurs(dico)`, `obtenir(dico cle defaut)`, `trier(liste)`,
  `type(x)`, `leve(message)`, `arguments()`

### Dictionnaires

```
soit ages = {"Awa": 20, "Paul": 31}
ages["Zoé"] = 12
affiche obtenir(ages "Marc" "inconnu")
pour chaque nom dans ages alors:
    affiche nom ages[nom]
```

### Erreurs

```
essaie:
    affiche 1 / 0
attrape e:
    affiche "Raté :" e
```

### Modules

Chaque fichier `.elg` peut être importé comme module, avec ses fonctions
et variables accessibles via `module.nom`. Le chemin est relatif au
fichier qui importe (les imports imbriqués fonctionnent).

```
importe "modules/mathutils.elg" comme math

affiche math.PI
affiche math.carre(5)
```

Sans `comme alias`, le nom du module est déduit du nom de fichier
(`"mathutils.elg"` → `mathutils`). Un module n'est chargé qu'une seule
fois même s'il est importé plusieurs fois (mis en cache par chemin), et
un import circulaire est détecté et signalé comme erreur plutôt que de
boucler indéfiniment.

### Bibliothèque standard

Le dossier [`bibliotheque/`](bibliotheque/) contient un petit équivalent
des modules `math`, `os` et `socket` de Python (plus des boîtes de
dialogue simples), sous forme de fichiers `.elg` important les fonctions
natives correspondantes (implémentées en C dans `c/natifs_*.c`).

Ces modules-là s'importent **sans chemin**, par leur simple nom (comme
`import math` en Python) :

```
importe math
importe os
importe reseau
importe gui
importe texte
importe temps
importe web

affiche math.racine(2)
affiche os.fichier_existe("notes.txt")
soit s = reseau.connecter("example.com" 80)
gui.message("Titre" "Un message")
affiche texte.majuscules("bonjour")
affiche temps.formater(temps.maintenant() "%Y-%m-%d")
```

`importe <nom>` (identifiant nu, sans guillemets) est résolu contre le
dossier `bibliotheque/` fourni à côté de l'exécutable, quel que soit le
dossier depuis lequel le script est lancé (contrairement à `importe
"chemin.elg"`, résolu relativement au script). Un alias reste possible
(`importe math comme m`). Importer un nom qui n'existe pas dans la
bibliothèque standard donne une erreur claire listant les modules
disponibles ; la liste est aussi accessible via `easylang --aide
modules` (voir [Utilisation](#utilisation)).

Ce mécanisme est réservé aux modules ci-dessous. Pour importer votre
propre fichier `.elg` (les vôtres, ou ceux de quelqu'un d'autre), la
syntaxe historique par chemin continue de fonctionner exactement comme
avant (voir [Modules](#modules) plus haut) : `importe "chemin.elg"`.

- **`web`** : `lire`, `servir`, `echapper` (voir [Module web](#module-web)).
- **`math`** : `racine`, `puissance`, `sin`, `cos`, `tan`, `abs`,
  `plancher`, `plafond`, `arrondi`, `log`, `exp`, `alea`, `alea_entier`,
  `min`, `max`, constantes `PI` et `E`.
- **`os`** : `fichier_existe`, `lire_fichier`, `ecrire_fichier`,
  `ajouter_fichier`, `supprimer_fichier`, `repertoire_courant`,
  `variable_environnement`, `horodatage`, `dormir`. `lire_fichier` sur un
  fichier absent retourne `rien` (pas une erreur : c'est un cas normal
  pour ce type d'opération, à la différence des erreurs de programme qui
  arrêtent le script).
- **`reseau`** : client TCP basique (`connecter`, `envoyer`, `recevoir`,
  `fermer`). Pas de serveur, pas de HTTP/TLS : juste un socket brut.
- **`gui`** : deux niveaux. `message(titre texte)` / `question(titre
  texte)` sont de simples boîtes de dialogue (vraie boîte Win32
  `MessageBoxW` sous Windows, repli console ailleurs pour rester
  exécutable et testable partout). `creer(titre largeur hauteur)`,
  `bouton`, `etiquette`, `champ_texte`, `lire_champ`, `definir_champ`,
  `sur_clic(bouton fonction)` et `executer()` créent de **vraies
  fenêtres Win32** avec de vrais composants et de vrais événements (un
  clic sur un bouton peut rappeler directement une fonction Easy
  Language) ; disponible uniquement sous Windows (`.exe`), erreur claire
  ailleurs. Exemple complet dans
  [`bibliotheque/gui.elg`](bibliotheque/gui.elg).
- **`texte`** : `decouper` (split), `joindre` (join), `remplacer`,
  `majuscules`, `minuscules`, `rogner` (trim), `commence_par`,
  `finit_par`, `sous_texte` (substring, indices bornés sans erreur),
  `inverse`, `position` (index ou `-1`), `contient_texte`.
- **`temps`** : `maintenant` (horodatage courant), `annee`, `mois`,
  `jour`, `heure`, `minute`, `seconde`, `jour_semaine` (0 = dimanche),
  `formater(horodatage motif)` avec les codes `strftime` standards
  (`%Y-%m-%d %H:%M:%S`, etc.). Toutes ces fonctions décomposent un
  horodatage (le même type que `os.horodatage()`) dans le fuseau horaire
  local de la machine.

Ces fonctions natives sont aussi appelables directement sans import
(`affiche racine(4)`), le module ne fait qu'ajouter un espace de noms.

### Commentaires

```
# ceci est un commentaire
```

## Limitations connues

- L'éditeur graphique (Win32) n'a pas pu être testé visuellement dans cet
  environnement de developpement (pas de Windows/Wine disponible) ; sa
  compilation croisee reussit sans erreur, mais un test manuel sur une
  vraie machine Windows est recommande.

Deux anciennes limitations de cette section ont ete corrigees :

- **Fermetures (closures).** Une fonction definie a l'interieur d'un bloc
  (`si`/boucle/appel de fonction) peut maintenant etre retournee ou
  stockee ailleurs et rester appelable, en gardant ses variables
  capturees, meme apres la fin de ce bloc :
  ```
  fonction creer_compteur():
      soit n = 0
      fonction incrementer():
          n = n + 1
          retourne n
      retourne incrementer

  soit compte = creer_compteur()
  affiche compte()   # 1
  affiche compte()   # 2
  ```
- **Ambiguite `3 -4`.** Un `-` precede d'une espace mais colle a
  l'operande suivant (aucune espace apres) marque desormais le debut
  d'un nouvel argument plutot qu'une continuation de l'expression
  courante (meme principe que Ruby pour le meme probleme) :
  `affiche 3 -4` affiche maintenant deux arguments (`3 -4`), alors que
  `affiche 3 - 4` et `affiche 3-4` (espaces des deux cotes, ou aucune)
  restent des soustractions (`-1`), inchangees.
- **Ambiguite `f(x [1 2])`.** Meme famille de probleme que `3 -4`, mais
  pour `[` : sans virgule dans les arguments, `f(x [1 2])` etait lu
  comme l'indexation `x[1 2]` plutot que deux arguments distincts (`x`,
  puis le litteral de liste `[1 2]`). Un `[` colle a ce qui le precede
  (aucune espace avant, comme toujours pour indexer : `fruits[0]`) reste
  de l'indexation ; un `[` precede d'une espace marque desormais le
  debut d'un nouvel argument.

Ces additions (et les precedentes) sont exercees ensemble dans
[`exemples/nouveautes_demo.elg`](exemples/nouveautes_demo.elg), un
script qui verifie chaque fonctionnalite et affiche un bilan.

## Performance

Les fonctions et les boucles sont compilées pour une petite machine à registres
(`c/machine.c`) : les variables y sont des cases numérotées, trouvées une fois
pour toutes, et un appel de fonction n'y repasse pas par le C. Les blocs qui
créent une fonction ou une classe restent exécutés par le parcours de l'arbre
(`c/interpreteur.c`), qui sert aussi au débogueur.

Temps en secondes, démarrage compris, sur la même machine :

| Programme | 1.1.1 | 1.2.0 | Python 3.14 |
|---|---|---|---|
| `fib(32)` récursif | 0,47 | 0,14 | 0,20 |
| `pour`, 5 millions de tours | 0,18 | 0,07 | 0,29 |
| `tantque`, 4 millions de tours | 0,24 | 0,05 | 0,31 |
| Tri à bulles, 1 800 nombres | 0,19 | 0,04 | 0,10 |
| Mandelbrot, 200 x 200 | 0,19 | 0,04 | 0,10 |
| Compter des mots, 2 millions | 0,30 | 0,06 | 0,17 |
| Un million de `f"..."` | 0,37 | 0,07 | 0,18 |
| Trier 500 000 nombres | 0,12 | 0,09 | 0,23 |

Ce sont des petits programmes : ils comparent les langages eux-mêmes, pas des
bibliothèques de calcul comme NumPy.

## VS Code

Le dossier [`vscode/`](vscode/) contient une extension : couleurs, suggestions,
modèles de code et bouton Lancer. Elle s'installe depuis le
[magasin de VS Code](https://marketplace.visualstudio.com/items?itemName=abiye-enzo.easy-language-elg).
`python3 vscode/construire.py` fabrique le fichier `.vsix`.

## Distribution sous Windows

Aucune dépendance à installer sur la machine cible : les trois `.exe`
(`easylang.exe`, `easy_debogueur.exe`, `easy_editeur.exe`) ne
dépendent que de DLL systeme presentes par defaut sur Windows
(`kernel32`, `msvcrt`, `user32`, `gdi32`, `comdlg32`, `comctl32` pour la
barre d'outils/d'état de l'éditeur, `ws2_32` pour le reseau). Voir
[`packaging/README.md`](packaging/README.md) pour la compilation, et
[`packaging/installateur.iss`](packaging/installateur.iss) pour
l'installateur (menu Demarrer, association `.elg`, ajout au `PATH`).

## Licence

MIT, © 2026 Abiye Enzo / AE Corporation. Vous pouvez utiliser, modifier et
redistribuer Easy Language, y compris dans un produit commercial, en gardant
la mention de l'auteur. Voir [`LICENSE`](LICENSE).
