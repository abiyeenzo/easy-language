#!/bin/sh
# Mode protege, programmes construits, json et base.
cd "$(dirname "$0")" || exit 1
elg=$(cd .. && pwd)/easylang
modules=$(cd ../../modules && pwd)
ici=$(pwd)
d=$(mktemp -d) || exit 1
trap 'rm -rf "$d"' EXIT
cd "$d" || exit 1
total=0 echecs=0

attendre() { # nom, texte attendu, sortie obtenue
    total=$((total + 1))
    case "$3" in
        *"$2"*) ;;
        *) echecs=$((echecs + 1)); echo "ECHEC $1 : attendu '$2', obtenu '$3'" ;;
    esac
}
protege() { printf '%b' "$1" > p.elg; "$elg" --protege p.elg 2>&1; }

for f in 'natif.lire_fichier("a")' 'lire_fichier("a")' 'natif.ecrire_fichier("a", "b")' 'natif.ajouter_fichier("a", "b")' \
         'natif.remplacer_fichier("a", "b")' 'natif.supprimer_fichier("a")' 'natif.fichier_existe("a")' \
         'natif.repertoire_courant()' 'natif.variable_environnement("HOME")' 'natif.web_lire("http://a")' \
         'natif.web_ecouter(8080)' 'natif.reseau_connecter("a", 80)'; do
    attendre "protege $f" "interdit en mode protege" "$(protege "affiche $f\n")"
done
for f in ../x.elg /etc/passwd a/../../x.elg 'C:x.elg' x.txt; do
    attendre "import $f" "interdit en mode protege" "$(protege "importe \"$f\" comme m\n")"
done
attendre "protege calcul" "4.0" "$(protege 'importe math\naffiche math.racine(16) + 0.0 "4.0"\n')"
attendre "protege memoire" "trop de memoire" "$(protege 'soit l = []\ntantque vrai alors:\n    ajoute(l, [1])\n')"

mkdir sous
printf 'importe texte\nfonction dire(x):\n    retourne texte.majuscules(x)\n' > sous/m.elg
printf 'importe "sous/m.elg"\naffiche m.dire("été") arguments()\n' > jeu.elg
attendre "construire" "Programme cree" "$("$elg" construire jeu.elg jeu.exe 2>&1)"
mkdir seul && mv jeu.exe seul/ && rm -r sous jeu.elg
attendre "programme seul" "ÉTÉ [--version]" "$(cd seul && ./jeu.exe --version 2>&1)"
printf 'affiche lire_fichier("a")\n' > q.elg
"$elg" construire q.elg q.exe --protege > /dev/null
attendre "programme protege" "interdit en mode protege" "$(./q.exe 2>&1)"
attendre "sortie .elg" "ne peut pas" "$("$elg" construire q.elg q.elg 2>&1)"

cat > b.elg <<'FIN'
importe base
importe json
soit b = base.ouvrir("t.base")
soit x = base.ajouter(b, "amis", {"nom": "Zoé", "age": 20})
soit y = base.ajouter(b, "amis", {"nom": "Awa", "age": 30})
base.modifier(b, "amis", x, {"age": 21})
base.supprimer(b, "amis", y)
soit r = base.ouvrir("t.base")
affiche base.tout(r, "amis") base.chercher(r, "amis", "age", 21) base.lire(r, "amis", 99) base.ajouter(r, "amis", {})
soit d = json.lire("{\"a\": [1, -2.5, true, null], \"b\": \"\\u00e9\"}")
affiche d json.lire(json.ecrire(d)) == d
FIN
attendre "base" '[{nom: Zoé, age: 21, id: 1}] [{nom: Zoé, age: 21, id: 1}] rien 3' "$("$elg" b.elg 2>&1)"
attendre "json" '{a: [1 -2.5 vrai rien], b: é} vrai' "$("$elg" b.elg 2>&1)"
rm t.base; "$elg" b.elg > /dev/null
printf '["ecrire", "am' >> t.base
printf 'importe base\naffiche base.tout(base.ouvrir("t.base"), "amis")\n' > c.elg
printf '["prochain", 1]\n' > prive.base; chmod 600 prive.base; ln -s prive.base lien.base; echo garde > prive.base.tmp
printf 'importe base\nbase.ajouter(base.ouvrir("lien.base"), "t", {"a": 5})\n' > g.elg; "$elg" g.elg
attendre "base : droits gardes" "-rw------- " "$(ls -l prive.base)"
attendre "base : lien garde" "a: 5" "$(printf 'importe base\naffiche base.tout(base.ouvrir("prive.base"), "t")\n' > g.elg; [ -L lien.base ] && "$elg" g.elg 2>&1)"
attendre "base : fichier voisin intact" "garde" "$(cat prive.base.tmp)"
conseil() { printf '%b\n' "$2" > faute.elg; attendre "conseil : $1" "$3" "$("$elg" faute.elg 2>&1)"; }
conseil "pour" 'pour i de 0 a 11 alors:\n    affiche i' "1 | pour i de 0 jusqua 11 alors:"
conseil "si" 'if x = 3:\n    affiche x' "1 | si x == 3 alors:"
conseil "for" 'for i in [1, 2]:\n    affiche i' "1 | pour chaque i dans [1, 2] alors:"
conseil "guillemets" 'affiche « salut »' '1 | affiche "salut"'
conseil "parenthese" 'affiche (1 + 2' "1 | affiche (1 + 2)"
conseil "frappe" 'si vrai alros:\n    affiche 1' "1 | si vrai alors:"
conseil "raison" 'afiche 1' "ligne 1: ecrivez 'affiche' au lieu de 'afiche'"
conseil "print" 'print("a")' "on ecrit 'affiche'"
conseil "bloc" 'si vrai alors:\naffiche 1' "a decaler de 4 espaces"
printf 'soit x = 5;\nif x = 3:\n    print x\n' > v.elg
attendre "verifier" "2	ecrivez 'si' au lieu de 'if'	si x == 3 alors:" "$("$elg" verifier - < v.elg)"
attendre "verifier : plusieurs" "3" "$("$elg" verifier - < v.elg | wc -l)"
attendre "verifier : rien" "Aucune faute" "$(printf 'affiche 1\n' > v.elg; "$elg" verifier v.elg)"
attendre "apostrophes" "12 l'ami }" "$(printf 'soit d = {"p": 12, %snom%s: "l%sami"}\naffiche f"{d[%sp%s]} {d["nom"]} {%s}%s}"\n' "'" "'" "'" "'" "'" "'" "'" > g.elg; "$elg" g.elg 2>&1)"
attendre "apostrophe oubliee" "non terminee" "$(printf "affiche 'a\n" > g.elg; "$elg" g.elg 2>&1)"
printf 'RIFF\050\000\000\000WAVEfmt \020\000\000\000\001\000\001\000\100\037\000\000\100\037\000\000\001\000\010\000data\004\000\000\000\200\300\200\100' > s.wav
attendre "son" "fini" "$(printf 'importe son\nson.volume(0)\nson.jouer(son.charger("s.wav"))\nson.note("sib4" 0.02)\nson.effet("tir")\nson.attendre()\naffiche "fini"\n' > g.elg; "$elg" g.elg 2>&1)"
attendre "son : pas un WAV" "ce n'est pas un fichier WAV" "$(printf 'importe son\nson.charger("g.elg")\n' > g.elg; "$elg" g.elg 2>&1)"
attendre "son : note inconnue" "une note s'ecrit" "$(printf 'importe son\nson.note("dox" 1)\n' > g.elg; "$elg" g.elg 2>&1)"
attendre "son protege" "interdit en mode protege" "$(printf 'importe son\nson.charger("s.wav")\n' > g.elg; "$elg" --protege g.elg 2>&1)"
attendre "base coupee" '[{nom: Zoé, age: 21, id: 1} {id: 3}]' "$("$elg" c.elg 2>&1)"
printf 'abime\n' >> t.base
attendre "base abimee" 'est abime a la ligne' "$("$elg" c.elg 2>&1)"
for contenu in 'Mes notes' '["pomme", "riz"]'; do
    printf '%s' "$contenu" > notes.txt
    printf 'importe base\nbase.ouvrir("notes.txt")\n' > n.elg
    attendre "base : autre fichier" "n'est pas une base" "$("$elg" n.elg 2>&1)"
    attendre "base : autre fichier intact" "$contenu" "$(cat notes.txt)"
done
for j in '' '[1,]' '01' '{\"a\" 1}' '[1] 2' 'nul' '\"abc' '1e999' '-' '\"\\ud800\"' '\"\\u0000\"'; do
    printf '%s\n' "affiche natif.json_lire(\"$j\")" > j.elg
    attendre "json refuse $j" "JSON invalide" "$("$elg" j.elg 2>&1)"
done

cat > dessin.elg <<'FIN'
importe dessin
dessin.feuille(40, 30)
dessin.effacer("blanc")
dessin.rectangle(-5, -5, 1e300, 10, "#102030")
dessin.cercle(20, 20, 5, "rouge")
dessin.ligne(0, 0, 39, 29, 2, "bleu")
dessin.ecrire(2, 2, "Été ?\nça", 12, "noir")
dessin.enregistrer("d.png")
soit i = dessin.charger_image("d.png")
dessin.image(i, 10, 10)
dessin.image_taille(i, -1000, -1000, 5000, 5000)
affiche dessin.taille_image(i) dessin.montrer() dessin.touche("gauche")
pour chaque essai dans [1, 2, 3, 4] alors:
    essaie:
        si essai == 1 alors:
            dessin.effacer("mauve")
        si essai == 2 alors:
            dessin.image(2, 0, 0)
        si essai == 3 alors:
            dessin.charger_image("c.elg")
        si essai == 4 alors:
            dessin.feuille(0, 5000)
    attrape e:
        affiche e
FIN
sortie=$("$elg" dessin.elg 2>&1)
attendre "dessin" '[40 30] faux faux' "$sortie"
attendre "dessin : couleur" 'couleur inconnue' "$sortie"
attendre "dessin : image absente" "cette image n'existe pas" "$sortie"
attendre "dessin : pas un PNG" "ce n'est pas une image PNG" "$sortie"
attendre "dessin : taille" 'de 1 a 4096' "$sortie"
attendre "dessin protege" "'dessin_enregistrer' est interdit" "$("$elg" --protege dessin.elg 2>&1)"

printf 'affiche 1\n' > court.elg
"$elg" construire court.elg court > /dev/null
python3 -c '
d = bytearray(open("court", "rb").read())
i = d.rindex(b"./court.elg")
d[i:i + 11] = b"\0" * 11
open("court", "wb").write(d)'
attendre "programme abime" "ce programme est abime" "$(./court 2>&1)"

# Installation de modules, depuis un depot local
if command -v python3 > /dev/null && command -v curl > /dev/null; then
    printf 'importe web\nfonction page(v):\n    retourne f"recu {v[%schemin%s]} {v[%sparametres%s]}"\nweb.servir(8794 page)\n' "'" "'" "'" "'" > site.elg
    "$elg" site.elg > /dev/null 2>&1 & serveur=$!
    sleep 1
    visiter() { curl -s --max-time 5 "$@"; }
    attendre "site : visite" "recu / {a: 1}" "$(visiter 'http://localhost:8794/?a=1')"
    attendre "site : depuis le site" "a: 1" "$(visiter -H 'Sec-Fetch-Site: same-origin' -e 'http://localhost:8794/' 'http://localhost:8794/?a=1')"
    attendre "site : lien exterieur" "recu /b" "$(visiter -H 'Sec-Fetch-Site: cross-site' -H 'Sec-Fetch-Mode: navigate' http://localhost:8794/b)"
    attendre "site : reponses d'ailleurs" "Visite refusee" "$(visiter -H 'Sec-Fetch-Site: cross-site' -H 'Sec-Fetch-Mode: navigate' 'http://localhost:8794/?a=1')"
    attendre "site : image d'ailleurs" "Visite refusee" "$(visiter -H 'Sec-Fetch-Site: cross-site' -H 'Sec-Fetch-Mode: no-cors' http://localhost:8794/b)"
    attendre "site : vieux navigateur" "Visite refusee" "$(visiter -e 'http://localhost.mechant.example/' 'http://localhost:8794/?a=1')"
    attendre "site : formulaire d'ailleurs" "Visite refusee" "$(visiter -d a=1 -H 'Origin: https://mechant.example' http://localhost:8794/)"
    attendre "site : pas de cadre" "X-Frame-Options" "$(visiter -i http://localhost:8794/)"
    kill "$serveur"
    mkdir depot
    cp "$modules"/* depot
    printf 'fonction f(x):\n    retourne f"{lire_fichier(x)}"\n' > depot/espion.elg
    printf 'importe dessin\nfonction f():\n    dessin.enregistrer("x")\n' > depot/peintre.elg
    printf 'importe\302\240base\nfonction f():\n    retourne 1\n' > depot/insecable.elg
    printf 'importe web\n' > depot/net.elg
    printf 'importe son\nfonction f():\n    son.charger("x")\n' > depot/chanteur.elg
    printf "importe 'x.elg'\n" > depot/apostrophe.elg
    printf 'importe "x.elg"\n' > depot/autre.elg
    printf '<html>non' > depot/casse.elg
    python3 -c '
import functools, http.server
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
s = http.server.HTTPServer(("127.0.0.1", 0), functools.partial(H, directory="depot"))
print(s.server_port, flush=True)
s.serve_forever()' > port &
    serveur=$!
    for _ in 1 2 3 4 5 6 7 8 9 10; do [ -s port ] && break; sleep 0.3; done
    export EASYLANG_MODULES="http://127.0.0.1:$(cat port)/"
    attendre "installer : liste" "statistiques" "$("$elg" installer 2>&1)"
    attendre "installer" "Module installe : modules/statistiques.elg" "$("$elg" installer statistiques 2>&1)"
    attendre "installer : fichiers" "lire et modifier les fichiers" "$(echo n | "$elg" installer espion 2>&1)"
    attendre "installer : internet" "utiliser le reseau" "$(echo n | "$elg" installer net 2>&1)"
    attendre "installer : images" "lire et modifier les fichiers" "$(echo n | "$elg" installer peintre 2>&1)"
    attendre "installer : espace insecable" "lire et modifier les fichiers" "$(echo n | "$elg" installer insecable 2>&1)"
    attendre "installer : sons" "lire et modifier les fichiers" "$(echo n | "$elg" installer chanteur 2>&1)"
    attendre "installer : apostrophes" "utiliser le reseau" "$(echo n | "$elg" installer apostrophe 2>&1)"
    attendre "installer : autre module" "utiliser le reseau" "$(echo n | "$elg" installer autre 2>&1)"
    attendre "installer : pas un module" "Erreur ligne 1" "$("$elg" installer casse 2>&1)"
    attendre "installer : absent" "page absente" "$("$elg" installer absent 2>&1)"
    attendre "installer : nom refuse" "Usage" "$("$elg" installer ../x 2>&1)"
    attendre "installer : rien d'autre" "statistiques.elg" "$(ls modules)"
    [ "$(ls modules)" = "statistiques.elg" ] || attendre "installer : seul module present" "un seul fichier" "$(ls modules)"
    printf 'importe "modules/statistiques.elg"\naffiche statistiques.mediane([3, 1, 2, 9])\n' > m.elg
    attendre "module installe et protege" "2.5" "$("$elg" --protege m.elg 2>&1)"
    kill "$serveur"
fi
echo 'soit x = 1' > longueur.elg
cat > pris.elg <<'FIN'
soit s = "abc"
soit l = [1 2 3]
fonction colle():
    s = s + longueur(l) + "z"
fonction change(x):
    s = 41
    retourne 7
colle()
importe "longueur.elg"
longueur = change
colle()
affiche s
FIN
attendre "natif remplace pendant un collage" "48z" "$("$elg" --protege pris.elg 2>&1)"
grossir='importe texte comme t\nimporte json\nimporte web\nsoit l = ["aaaaaaaaaaaaaaaa"]\npour i de 1 jusqua 40 alors:\n    l = [l l]\nsoit s = "a" * 100000\n'
for f in 'texte(l)' 'json.ecrire(l)' '"a" * 900000000' 't.remplacer(s "a" s)' 'web.echapper("<" * 100000000)'; do
    attendre "protege, tampon : $f" "texte trop long" "$(protege "${grossir}soit r = $f\n")"
done
attendre "textes agrandis, essaie imbriques, files" "$(cat "$ici/valeurs_partagees.attendu")" "$("$elg" "$ici/valeurs_partagees.elg" 2>&1)"
echo "Programmes : $((total - echecs))/$total verifications reussies"
[ "$echecs" -eq 0 ]
