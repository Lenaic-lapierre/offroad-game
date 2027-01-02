#!/bin/sh
# Des images de la jeep faites par le processeur seul, sans carte graphique. La copie doit etre compilee (Tests/copy-build.sh).
#   sh Tools/dessine-jeep.sh             toutes les vues, dans Intermediate/Dessin
#   sh Tools/dessine-jeep.sh 1,4         certaines vues
cd "$(dirname "$0")/.." || exit 1
copy="Saved/CopieEssai"; out="Intermediate/Dessin"; mkdir -p "$out"; rm -f "$out"/*.bmp "$copy/Saved/jeep.dessin"
[ Intermediate/Outils/Dessin.exe -nt Tools/Dessin.cpp ] || sh Tools/compile.sh Intermediate/Outils/Dessin.exe Tools/Dessin.cpp || exit 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$copy/Tests/play-test.ps1" -Parts voiture -More -OffroadTerrainEssai
[ -f "$copy/Saved/jeep.dessin" ] || { echo "DESSIN : ECHEC"; exit 1; }
while read -r name view; do
	case ",${1:-tout}," in *,tout,*|*",${name%%_*},"*) Intermediate/Outils/Dessin.exe "$copy/Saved/jeep.dessin" "$out/$name.bmp" 960 540 $view || echo "$name : ECHEC" ;; esac
done <<FIN
1_avant 900 0 40 0 0 18 26
2_cote -6 -1050 30 -6 0 18 27
3_arriere -900 0 45 0 0 18 26
4_trois_quarts 700 -560 105 5 0 10 29
5_trois_quarts_arriere -690 560 130 -15 0 10 29
6_conducteur -12 -34 78 90 -28 60 85
7_dessus 260 -230 480 -5 0 40 36
8_face_pres 330 -130 45 150 -12 8 40
9_roue 190 -260 0 100 -70 -20 36
10_interieur -14 -34 70 40 12 22 95
11_sieges 30 0 92 -60 0 28 85
12_poignee -12 -34 78 14 -63 36 85
13_dessous 300 -300 -60 0 0 -20 45
FIN
