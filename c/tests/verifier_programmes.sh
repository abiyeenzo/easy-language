#!/bin/sh
# Mode protege, programmes construits, json et base.
cd "$(dirname "$0")" || exit 1
elg=$(cd .. && pwd)/easylang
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
attendre "base coupee" '[{nom: Zoé, age: 21, id: 1} {id: 3}]' "$("$elg" c.elg 2>&1)"
printf 'abime\n' >> t.base
attendre "base abimee" 'est abime a la ligne' "$("$elg" c.elg 2>&1)"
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
echo "Programmes : $((total - echecs))/$total verifications reussies"
[ "$echecs" -eq 0 ]
