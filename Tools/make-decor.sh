#!/bin/sh
# Range les scans du style photorealiste dans Content/Decor. Une seule fois, apres Tools/download-scans.sh et Tools/pack-scans.ps1.
# Avec des noms, refait seulement ceux-la : sh Tools/make-decor.sh couches boulder_01
cd "$(dirname "$0")/.." || exit 1
root="$PWD"; copy="Saved/CopieEssai"; mkdir -p "$copy/Content"
[ $# -gt 0 ] && export OFFROAD_DECOR="$*"
export OFFROAD_ROOT="$(cygpath -m "$root")"
log="$copy/Saved/decor.log"
"/d/epicgame/unreal_engine/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$(cygpath -w "$root/$copy")\\Offroad.uproject" \
	-run=pythonscript "-script=$OFFROAD_ROOT/Tools/make_decor.py" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities \
	-unattended -nosplash -nullrhi "-abslog=$(cygpath -w "$root/$log")" > /dev/null 2>&1
grep -aE "DECOR|LogPython: Error|Fatal" "$log" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-330
grep -aq "DECOR FINI" "$log" && ! grep -aq "DECOR : ECHEC" "$log" || { echo "DECOR : ECHEC"; exit 1; }
mkdir -p Content/Decor && cp -r "$copy"/Content/Decor/. Content/Decor/
du -sm Content/Decor
