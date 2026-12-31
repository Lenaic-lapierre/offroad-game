#!/bin/sh
# Refabrique Sons/Prets a partir des enregistrements du dossier Sons (voir Sons/A-TELECHARGER.md).
cd "$(dirname "$0")/.." || exit 1
mkdir -p Intermediate/TestsSons Saved/AnalyseSons
vs="$("/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -property installationPath)"
printf '@echo off\r\ncd /d "%s"\r\nset "PATH=%%PATH%%;%%ProgramFiles(x86)%%\\Microsoft Visual Studio\\Installer"\r\ncall "%s\\VC\\Auxiliary\\Build\\vcvars64.bat" -vcvars_ver=14.50 >nul || exit /b 1\r\ncl /nologo /std:c++20 /utf-8 /O2 /W3 /EHsc Tools\\SoundPrep.cpp /Fo:Intermediate\\TestsSons\\ /Fe:Intermediate\\TestsSons\\SoundPrep.exe\r\n' \
	"$(cygpath -w "$PWD")" "$vs" > Intermediate/TestsSons/prep.bat
cmd.exe //c 'Intermediate\TestsSons\prep.bat' | iconv -f CP850 -t UTF-8 -c | grep -iE "error|warning"
[ -f Intermediate/TestsSons/SoundPrep.exe ] || exit 1
./Intermediate/TestsSons/SoundPrep.exe
