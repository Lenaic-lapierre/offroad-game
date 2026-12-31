#!/bin/sh
# Photographie les sapins scannes de trois cotes, pour les montrer de loin. Demande la carte graphique et la copie de travail (Tests/copy-build.sh).
# Ensuite : sh Tools/make-styles.sh realiste
cd "$(dirname "$0")/.." || exit 1
copy="Saved/CopieEssai"
rm -f "$copy/Saved/Sapins/couleur.png" "$copy/Saved/Sapins/pente.png"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$copy/Tests/play-test.ps1" -Parts portraits -Images -Adapter 0 -Height 360
[ -s "$copy/Saved/Sapins/couleur.png" ] && [ -s "$copy/Saved/Sapins/pente.png" ] || { echo "PORTRAITS : ECHEC"; exit 1; }
mkdir -p Decor/Source/sapins && cp "$copy"/Saved/Sapins/*.png Decor/Source/sapins/
