#!/bin/sh
# Les vrais chemins et cours d'eau (dont les bisses) du val d'Anniviers, dans Monde/Source/Chemins.
# Source : Office federal de topographie swisstopo (swissTLM3D), gratuit, a citer : (c) swisstopo.
# Demande seulement la zone de la carte, page par page. A refaire seulement si la carte change.
cd "$(dirname "$0")/.." || exit 1
to=Monde/Source/Chemins; mkdir -p "$to"
api="https://api3.geo.admin.ch/rest/services/api/MapServer/identify"
# Est et nord de la carte, avec 100 m de marge (World.h).
east0=${EAST0:-2604900}; east1=${EAST1:-2623100}; north0=${NORTH0:-1096900}; north1=${NORTH1:-1120100}
midE=$(((east0 + east1) / 2)); midN=$(((north0 + north1) / 2))
for layer in strassen gewaessernetz wanderwege; do
	n=0
	for box in "$east0,$north0,$midE,$midN" "$midE,$north0,$east1,$midN" "$east0,$midN,$midE,$north1" "$midE,$midN,$east1,$north1"; do
		n=$((n + 1)); offset=0
		while :; do
			file="$to/$layer-$n-$offset.json"
			if [ ! -s "$file" ]; then
				curl -sS --fail --retry 3 --retry-delay 5 --max-time 90 -o "$file.part" "$api?geometryType=esriGeometryEnvelope&geometry=$box&imageDisplay=1000,1000,96&mapExtent=$box&tolerance=0&sr=2056&geometryFormat=geojson&lang=fr&limit=200&offset=$offset&layers=all:ch.swisstopo.swisstlm3d-$layer" || { echo "ECHEC $layer $box $offset"; rm -f "$file.part"; exit 1; }
				mv "$file.part" "$file"; sleep 1
			fi
			count=$(grep -o '"featureId"' "$file" | wc -l)
			[ "$count" -lt 200 ] && break
			offset=$((offset + 200))
		done
	done
	echo "$layer : $(cat "$to/$layer"-*.json | grep -o '"featureId"' | wc -l) objets, $(du -ch "$to/$layer"-*.json | tail -1 | cut -f1)"
done
