#!/bin/sh
# Refabrique Content/Materials a partir de make_materials.py, dans la copie de travail, puis recupere le resultat.
#   sh Tools/make-materials.sh          tous
#   sh Tools/make-materials.sh rain     un seul (ground, water, concrete, rain, far, lake, tree, stone)
cd "$(dirname "$0")/.." || exit 1
root="$PWD"
copy="Saved/CopieEssai"
mkdir -p "$copy/Content" Content/Materials
least=8; [ $# -gt 0 ] && { export OFFROAD_MATERIALS="$*"; least=$#; }
log="$(cygpath -w "$root/$copy/Saved/materiaux.log")"
"/d/epicgame/unreal_engine/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$(cygpath -w "$root/$copy")\\Offroad.uproject" \
	-run=pythonscript "-script=$(cygpath -m "$root")/Tools/make_materials.py" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities \
	-unattended -nosplash -nullrhi "-abslog=$log" > /dev/null 2>&1
grep -aE "MATERIAU OK|Image neutre|LogPython: Error|Fatal" "$copy/Saved/materiaux.log" | sed 's/^\[[^]]*\]\[[^]]*\]//'
[ "$(grep -ac 'MATERIAU OK' "$copy/Saved/materiaux.log")" -ge "$least" ] || { echo "MATERIAUX : ECHEC"; exit 1; }
cp "$copy"/Content/Materials/*.uasset "$copy"/Content/Materials/repere.txt Content/Materials/
ls -la Content/Materials
