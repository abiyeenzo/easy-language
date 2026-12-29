#!/bin/sh
# Execute chaque exemple du guide et compare avec le resultat annonce.
# Blocs reconnus : elg (programme), clavier (saisie), resultat (sortie).
racine=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 1

tr -d '\r' < "$racine/GUIDE_UTILISATEUR.md" | awk '
    /^```/ && bloc { close(f); bloc = 0; next }
    /^```elg$/ { n++; f = n ".elg"; bloc = 1; next }
    /^```clavier$/ { f = n ".clavier"; bloc = 1; next }
    /^```resultat$/ { f = n ".resultat"; bloc = 1; next }
    /^```/ { f = "/dev/null"; bloc = 1; next }
    bloc { print > f }
'

total=0 echecs=0
for programme in *.elg; do
    n=${programme%.elg}
    total=$((total + 1))
    [ -f "$n.clavier" ] || : > "$n.clavier"
    "$racine/c/easylang" "$programme" < "$n.clavier" 2>&1 | tr -d '\r' > "$n.obtenu"
    if ! diff -u "$n.resultat" "$n.obtenu"; then
        echo "Guide : l'exemple $n ne donne pas le resultat annonce"
        echecs=$((echecs + 1))
    fi
done
echo "Guide : $((total - echecs))/$total exemples exacts"
[ "$total" -gt 0 ] && [ "$echecs" -eq 0 ]
