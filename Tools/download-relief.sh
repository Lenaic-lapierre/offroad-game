#!/bin/sh
# Telecharge dans Monde/Source le vrai relief et les photos aeriennes du val d'Anniviers (520 Mo).
# Source : Office federal de topographie swisstopo (swissALTI3D et SWISSIMAGE), gratuit, a citer : (c) swisstopo.
# Les listes de fichiers sont dans Tools/relief.txt et Tools/photos.txt.
cd "$(dirname "$0")/.." || exit 1
for kind in relief photos; do
	mkdir -p "Monde/Source/$kind"
	while read -r url; do [ -s "Monde/Source/$kind/$(basename "$url")" ] || echo "$url"; done < "Tools/$kind.txt" |
		(cd "Monde/Source/$kind" && xargs -r -P 6 -I{} curl -sSf --retry 3 --max-time 120 --remove-on-error -O {})
	echo "$kind : $(ls "Monde/Source/$kind" | wc -l) fichiers sur $(wc -l < "Tools/$kind.txt"), $(du -sm "Monde/Source/$kind" | cut -f1) Mo"
done
