#!/bin/sh
# Telecharge dans Decor/Source les scans du style photorealiste (620 Mo) : sols, roches, sapins, herbe, fleurs.
# Source : Poly Haven (polyhaven.com), licence CC0. La liste est dans Tools/scans.txt : fichier, somme md5, adresse.
cd "$(dirname "$0")/.." || exit 1
check() { [ -s "$1" ] && [ "$(md5sum < "$1" | cut -d' ' -f1)" = "$2" ]; }
cut -d' ' -f1 Tools/scans.txt | xargs -n1 dirname | sort -u | while read -r d; do mkdir -p "Decor/Source/$d"; done
while read -r file sum url; do [ -s "Decor/Source/$file" ] || printf 'url = "%s"\noutput = "Decor/Source/%s"\n' "$url" "$file"; done < Tools/scans.txt > Intermediate/scans.cfg
[ -s Intermediate/scans.cfg ] && curl -sS --retry 3 --max-time 900 --remove-on-error --parallel --parallel-max 5 -K Intermediate/scans.cfg
bad=0
while read -r file sum url; do check "Decor/Source/$file" "$sum" || { echo "ABIME : $file"; rm -f "Decor/Source/$file"; bad=1; }; done < Tools/scans.txt
echo "$(wc -l < Tools/scans.txt) fichiers, $(du -sm Decor/Source | cut -f1) Mo"
exit $bad
