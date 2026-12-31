#!/bin/sh
# Compile le projet dans Unreal et rend le vrai code de retour.
cd "$(dirname "$0")/.." || exit 1
mkdir -p Saved
"/d/epicgame/unreal_engine/UE_5.8/Engine/Build/BatchFiles/Build.bat" OffroadEditor Win64 Development \
	"-Project=$(cygpath -w "$PWD")\\Offroad.uproject" -WaitMutex -NoHotReload -MaxParallelActions=4 $OFFROAD_BUILD_ARGS > Saved/build.log 2>&1
code=$?
grep -aE "error [A-Z]+[0-9]+|warning [A-Z]+[0-9]+|[Ee]rror:|Result:|Total execution" Saved/build.log | sort -u | head -40
exit $code
