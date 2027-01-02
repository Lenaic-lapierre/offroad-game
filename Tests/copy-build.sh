#!/bin/sh
# Compile et teste une copie du projet : la version jouable reste intacte, meme pendant une partie.
#   Tests/copy-build.sh            compile
#   Tests/copy-build.sh virage     compile puis joue la partie "virage"
cd "$(dirname "$0")/.." || exit 1
copy="Saved/CopieEssai"
mkdir -p "$copy/Content"
mkdir -p "$copy/Tools"; cp -p Tools/moteur.sh "$copy/Tools/"
rm -rf "$copy/Source" "$copy/Config" "$copy/Tests"
# -p garde les dates : seuls les fichiers modifies sont recompiles.
cp -rp Source Config Tests Offroad.uproject "$copy/"
[ -d Content ] && cp -rp Content "$copy/"
# La carte est lourde : copiee seulement quand elle a change.
mkdir -p "$copy/Monde"; for f in Monde/anniviers.bin Monde/couleurs.jpg Monde/chemins.bin; do [ "$copy/$f" -nt "$f" ] || cp "$f" "$copy/$f"; done
[ -d Sons/Prets ] && mkdir -p "$copy/Sons" && cp -rp Sons/Prets "$copy/Sons/"
# Unreal refuse de compiler quand un jeu est ouvert, pour ne pas toucher a ses fichiers.
# La copie a ses propres fichiers : ce controle n'y sert a rien.
OFFROAD_BUILD_ARGS=-NoHotReloadFromIDE sh "$copy/Tests/build-unreal.sh" > "$copy/resume.txt" 2>&1
code=$?
iconv -f CP850 -t UTF-8 -c "$copy/resume.txt"
[ $code -eq 0 ] || { echo "COMPILATION ECHOUEE"; exit $code; }
[ $# -eq 0 ] && exit 0
list=$(echo "$*" | tr ' ' ',')
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& '$(cygpath -w "$PWD/$copy")\\Tests\\play-test.ps1' -Parts $list; exit \$LASTEXITCODE"
