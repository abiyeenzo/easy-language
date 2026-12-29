# Apprendre Easy Language

Ce guide part de zéro. Vous n'avez jamais programmé ? C'est prévu.

Un programme est une liste d'instructions que l'ordinateur suit **de haut en
bas**, une ligne à la fois. Avec Easy Language, ces instructions s'écrivent en
français.

Comment lire ce guide : recopiez chaque exemple, lancez-le, puis changez
quelque chose pour voir. Vous ne pouvez rien casser.

1. [Installer](#1-installer)
2. [Premier programme](#2-premier-programme)
3. [Les variables](#3-les-variables)
4. [Calculer](#4-calculer)
5. [Poser une question](#5-poser-une-question)
6. [Décider avec si](#6-décider-avec-si)
7. [Répéter](#7-répéter)
8. [Les listes](#8-les-listes)
9. [Les dictionnaires](#9-les-dictionnaires)
10. [Les fonctions](#10-les-fonctions)
11. [Prévoir les erreurs](#11-prévoir-les-erreurs)
12. [Les modules](#12-les-modules)
13. [Créer un site web](#13-créer-un-site-web)
14. [Au secours, ça ne marche pas](#14-au-secours-ça-ne-marche-pas)
15. [Aide-mémoire](#15-aide-mémoire)

## 1. Installer

**Windows**

1. Ouvrez <https://github.com/abiyeenzo/easy-language/releases>.
2. Téléchargez `EasyLanguage-installateur.exe`.
3. Double-cliquez dessus et suivez les étapes.
4. Ouvrez **Easy Language - Editeur**, sur le Bureau.

Pour ne rien installer, prenez plutôt `EasyLanguage-windows.zip`, extrayez-le
et ouvrez `easy_editeur.exe`.

**Linux**

Il faut `git`, `gcc` et `make`. Dans un terminal :

```text
git clone https://github.com/abiyeenzo/easy-language
cd easy-language/c
make linux
./easylang ../exemples/bonjour.elg
```

## 2. Premier programme

Écrivez cette ligne :

```elg
affiche "Bonjour !"
```

- **Dans l'éditeur Windows** : appuyez sur **F5**.
- **Dans un terminal** : enregistrez la ligne dans un fichier `bonjour.elg`,
  puis tapez `easylang bonjour.elg` (`./easylang bonjour.elg` sous Linux).

Résultat :

```resultat
Bonjour !
```

Bravo, vous avez programmé. `affiche` montre quelque chose à l'écran. Le texte
se met **toujours entre guillemets**.

Une ligne qui commence par `#` est une note pour vous. L'ordinateur l'ignore :

```elg
# Ceci est une note
affiche "Un" "Deux"
affiche 3
```

```resultat
Un Deux
3
```

**Essayer sans créer de fichier** : tapez `easylang --console`. Chaque ligne est
exécutée dès que vous appuyez sur Entrée. Pour sortir, tapez `quitter`.

## 3. Les variables

Une variable est une boîte avec une étiquette. `soit` crée la boîte :

```elg
soit prenom = "Awa"
soit age = 20
affiche prenom "a" age "ans"

age = 21
affiche f"L'an prochain, {prenom} aura {age} ans"
```

```resultat
Awa a 20 ans
L'an prochain, Awa aura 21 ans
```

- `soit` sert **une seule fois**, à la création. Ensuite, écrivez `age = 21`.
- Avec un `f` devant les guillemets, ce qui est entre `{ }` est remplacé par sa
  valeur.

## 4. Calculer

```elg
affiche 5 + 3
affiche 10 - 4
affiche 6 * 7
affiche 9 / 2
affiche 9 % 2
soit prix = 1000
prix += 500
affiche prix
```

```resultat
8
6
42
4.5
1
1500
```

`*` multiplie, `/` divise et `%` donne le reste de la division. `prix += 500`
veut dire « ajoute 500 à prix ».

## 5. Poser une question

`demande` attend une réponse au clavier et la range dans une variable :

```elg
demande(nom, "Votre nom : ")
demande(annee, "Votre année de naissance : ")
affiche "Bonjour" nom
affiche "En 2030, vous aurez" 2030 - annee "ans"
```

Si vous répondez `Awa` puis `2005` :

```clavier
Awa
2005
```

```resultat
Votre nom : Votre année de naissance : Bonjour Awa
En 2030, vous aurez 25 ans
```

(À l'écran, vos réponses et vos retours à la ligne apparaissent aussi.)

Dans l'éditeur Windows, tapez la réponse dans le champ **Entree**, en bas.

## 6. Décider avec si

```elg
soit age = 16

si age >= 18 alors:
    affiche "Vous êtes majeur"
sinon:
    affiche "Vous êtes mineur"
affiche "Fin"
```

```resultat
Vous êtes mineur
Fin
```

**La règle la plus importante du langage** : les lignes qui dépendent du `si`
sont décalées de **4 espaces**. C'est ce décalage qui dit à l'ordinateur où le
bloc commence et où il finit. Et la ligne d'avant se termine par `:`.

| Écriture | Sens |
|---|---|
| `a == b` | a est égal à b (deux signes égal) |
| `a != b` | a est différent de b |
| `a < b`, `a > b` | plus petit, plus grand |
| `a <= b`, `a >= b` | plus petit ou égal, plus grand ou égal |
| `x et y` | les deux sont vrais |
| `x ou y` | au moins un est vrai |
| `non x` | le contraire |

## 7. Répéter

Compter :

```elg
pour i de 1 jusqua 3 alors:
    affiche "Tour" i
```

```resultat
Tour 1
Tour 2
Tour 3
```

Répéter tant que quelque chose est vrai :

```elg
soit essence = 3
tantque essence > 0 alors:
    affiche "Je roule, reste" essence
    essence -= 1
affiche "Panne !"
```

```resultat
Je roule, reste 3
Je roule, reste 2
Je roule, reste 1
Panne !
```

`arrete` sort de la boucle, `continue` passe directement au tour suivant. Si un
programme tourne sans fin, **Ctrl + C** l'arrête dans un terminal.

## 8. Les listes

Une liste range plusieurs valeurs dans l'ordre :

```elg
soit courses = ["riz", "huile", "sel"]
ajoute(courses, "sucre")
affiche courses[0]
affiche longueur(courses)
affiche contient(courses, "sel")

pour chaque produit dans courses alors:
    affiche "- " + produit
```

```resultat
riz
4
vrai
- riz
- huile
- sel
- sucre
```

On compte **à partir de 0** : `courses[0]` est le premier élément, `courses[-1]`
le dernier. `retire(courses, 0)` enlève le premier, `trier(courses)` donne une
liste triée.

## 9. Les dictionnaires

Un dictionnaire associe un nom à une valeur, comme un répertoire téléphonique :

```elg
soit telephones = {"Awa": "0612", "Paul": "0699"}
telephones["Zoé"] = "0655"
affiche telephones["Paul"]
affiche obtenir(telephones, "Marc", "numéro inconnu")

pour chaque nom dans telephones alors:
    affiche nom telephones[nom]
```

```resultat
0699
numéro inconnu
Awa 0612
Paul 0699
Zoé 0655
```

`obtenir` permet de prévoir une réponse quand le nom n'existe pas.

## 10. Les fonctions

Une fonction est une recette : on l'écrit une fois, on l'utilise autant qu'on
veut. `retourne` donne le résultat :

```elg
fonction prix_total(prix, quantite):
    retourne prix * quantite

affiche prix_total(500, 3)
affiche prix_total(1200, 2)
```

```resultat
1500
2400
```

## 11. Prévoir les erreurs

Normalement, une erreur arrête le programme. Avec `essaie`, il continue :

```elg
essaie:
    affiche 10 / 0
attrape probleme:
    affiche "Raté :" probleme
affiche "Le programme continue"
```

```resultat
Raté : division par zero
Le programme continue
```

## 12. Les modules

Un module est une boîte à outils. On l'ouvre avec `importe` :

```elg
importe math
importe texte
affiche math.racine(16)
affiche texte.majuscules("bonjour")
```

```resultat
4
BONJOUR
```

| Module | Sert à |
|---|---|
| `math` | racine, arrondi, hasard, sinus... |
| `texte` | découper, remplacer, mettre en majuscules... |
| `temps` | date et heure |
| `os` | lire et écrire des fichiers |
| `web` | lire une page web, créer un petit site |
| `gui` | fenêtres et boutons (Windows) |
| `reseau` | connexions réseau directes |

`easylang --aide modules` donne le détail. Écrire puis relire un fichier :

```elg
importe os
os.ecrire_fichier("note.txt", "Acheter du pain")
affiche os.lire_fichier("note.txt")
os.supprimer_fichier("note.txt")
```

```resultat
Acheter du pain
```

Vous pouvez aussi importer votre propre fichier, avec des guillemets :
`importe "outils.elg" comme outils`.

## 13. Créer un site web

Recopiez ce programme et lancez-le :

```text
importe web

fonction page(visite):
    si visite["chemin"] == "/" alors:
        retourne "<h1>Mon premier site</h1><a href='/heure'>Voir la suite</a>"
    si visite["chemin"] == "/heure" alors:
        retourne "<h1>Bravo !</h1>"

web.servir(8080, page)
```

Ouvrez ensuite <http://localhost:8080> dans votre navigateur. Pour arrêter le
site : **Ctrl + C**.

- À chaque visite, Easy Language appelle votre fonction `page` et envoie ce
  qu'elle retourne.
- `visite["chemin"]` est la page demandée, `visite["parametres"]` contient les
  réponses d'un formulaire.
- Si la fonction ne retourne rien, le visiteur voit « Page introuvable ».

**À retenir** : passez toujours ce qu'un visiteur a écrit dans `web.echapper`
avant de l'afficher. Sinon, il pourrait glisser son propre code dans votre page :

```elg
importe web
affiche web.echapper("<b>Awa</b>")
```

```resultat
&lt;b&gt;Awa&lt;/b&gt;
```

Le site n'est visible que sur votre ordinateur. C'est fait pour apprendre et
pour vos outils personnels, pas pour être mis en ligne.

Pour lire une page sur internet : `web.lire("https://example.com")`. Deux
programmes complets vous attendent dans `exemples/web`.

## 14. Au secours, ça ne marche pas

Lisez le message : il donne le **numéro de la ligne** et recopie la ligne en
cause.

| Message | Ce qu'il faut faire |
|---|---|
| `variable inconnue` | Vérifiez l'orthographe, ou créez-la avec `soit`. Si c'est du texte, ajoutez les guillemets. |
| `vouliez-vous dire '...' ?` | C'est une faute de frappe : prenez le mot proposé. |
| `guillemet typographique` | Vous avez copié `“ ”` depuis un document. Retapez `"` au clavier. |
| `'(' jamais ferme` | Il manque une parenthèse `)`. |
| `index hors limites` | La liste est plus courte que ça. On compte à partir de 0. |
| `division par zero` | Vérifiez le nombre avant de diviser. |
| `recursion infinie` | Une fonction s'appelle elle-même sans jamais s'arrêter. |
| `le port 8080 est deja pris` | Votre site tourne déjà ailleurs. Fermez-le ou prenez 8081. |

Autres pièges fréquents : oublier `:` en fin de ligne, oublier le décalage de
4 espaces, ou écrire `=` au lieu de `==` dans un `si`.

**Avancer pas à pas.** Dans l'éditeur Windows, **F6** lance le débogueur, qui
s'arrête à chaque ligne. En terminal : `easy_debogueur programme.elg`.

| Commande | Effet |
|---|---|
| `n` | exécuter la ligne et passer à la suivante |
| `c` | continuer jusqu'au prochain point d'arrêt |
| `v` | voir toutes les variables |
| `p x` | voir la variable `x` |
| `ba 12` | s'arrêter à la ligne 12 |
| `br 12` | ne plus s'arrêter à la ligne 12 |
| `q` | quitter |

## 15. Aide-mémoire

```text
affiche "texte" x                  montrer
soit x = 5                         créer une variable
x = 6                              la changer
demande(x, "Question ? ")          poser une question

si x > 3 alors:                    décider
    ...
sinon:
    ...

pour i de 1 jusqua 10 alors:       compter
tantque x > 0 alors:               répéter
pour chaque e dans liste alors:    parcourir

fonction f(a, b):                  créer une fonction
    retourne a + b

essaie:                            prévoir une erreur
    ...
attrape e:
    ...

importe math                       ouvrir un module
```

Les virgules sont facultatives entre les valeurs : `f(1, 2)` et `f(1 2)` sont
identiques.

Une question ou un problème : <https://github.com/abiyeenzo/easy-language/issues>
