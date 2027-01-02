#!/bin/sh
# Ecrit le dossier d'Unreal 5.8 sur ce PC : l'emplacement habituel, sinon celui que donne le registre de Windows.
usual="/d/epicgame/unreal_engine/UE_5.8"
[ -d "$usual/Engine" ] && { echo "$usual"; exit 0; }
found=$(powershell.exe -NoProfile -Command "\$a=(Get-ItemProperty 'HKCU:\\SOFTWARE\\Epic Games\\Unreal Engine\\Builds' -ErrorAction SilentlyContinue).'5.8'; if (-not \$a) { \$a=(Get-ItemProperty 'HKLM:\\SOFTWARE\\EpicGames\\Unreal Engine\\5.8' -ErrorAction SilentlyContinue).InstalledDirectory }; \$a" | tr -d '\r')
[ -n "$found" ] || { echo "Unreal Engine 5.8 introuvable" >&2; exit 1; }
cygpath -u "$found"
