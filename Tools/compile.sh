#!/bin/sh
# Compile un petit outil C++ sans Unreal : Tools/compile.sh sortie.exe fichier.cpp ...
cd "$(dirname "$0")/.." || exit 1
exe=$(echo "$1" | tr '/' '\\'); shift
dir="Intermediate/Outils"; mkdir -p "$dir"
files=$(echo "$*" | tr '/' '\\')
vs="$("/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -property installationPath)"
want="-vcvars_ver=14.50"; ls "$vs/VC/Tools/MSVC" 2>/dev/null | grep -q "^14\.50" || want=""   # absent : celui qui est installe
bat="$dir/$(basename "$(echo "$exe" | tr '\\' '/')" .exe).bat"
printf '@echo off\r\ncd /d "%s"\r\nset "PATH=%%PATH%%;%%ProgramFiles(x86)%%\\Microsoft Visual Studio\\Installer"\r\ncall "%s\\VC\\Auxiliary\\Build\\vcvars64.bat" %s >nul || exit /b 1\r\ncl /nologo /MP /std:c++20 /utf-8 /O2 /W3 /EHsc /DOFFROADSIM_API= /I Source\\OffroadSim\\Public %s /Fo:Intermediate\\Outils\\ /Fe:%s\r\n' \
	"$(cygpath -w "$PWD")" "$vs" "$want" "$files" "$exe" > "$bat"
rm -f "$(echo "$exe" | tr '\\' '/')"   # sinon une compilation ratee relance l'ancien
cmd.exe //c "$(cygpath -w "$bat")" | iconv -f CP850 -t UTF-8 -c | grep -iE "error|warning"
[ -f "$(echo "$exe" | tr '\\' '/')" ]
