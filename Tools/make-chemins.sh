#!/bin/sh
# Fabrique Monde/chemins.bin : les vrais sentiers et bisses du val d'Anniviers, d'apres swisstopo (quelques secondes).
# A refaire apres Tools/make-world.sh, car leur hauteur vient de la carte.
cd "$(dirname "$0")/.." || exit 1
[ -d Monde/Source/Chemins ] || sh Tools/download-chemins.sh || exit 1
mkdir -p Intermediate/Monde Intermediate/Outils
perl Tools/chemins-en-texte.pl > Intermediate/Monde/chemins.txt || exit 1
sh Tools/compile.sh Intermediate/Outils/PathPrep.exe Tools/PathPrep.cpp Source/OffroadSim/Private/World.cpp Source/OffroadSim/Private/Soil.cpp || exit 1
./Intermediate/Outils/PathPrep.exe
