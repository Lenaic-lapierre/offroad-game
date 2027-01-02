# Compile et lance les tests du coeur de simulation, sans Unreal.  Un seul essai : run-tests.ps1 Pieces
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'Intermediate\Tests'
New-Item -ItemType Directory -Force $out | Out-Null

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$want = if (Get-ChildItem (Join-Path $vs 'VC\Tools\MSVC') -Filter '14.50*' -ErrorAction SilentlyContinue) { '-vcvars_ver=14.50' } else { '' }   # absent de ce PC : celui qui est installe

# 14.50 : le compilateur pris en charge par Unreal 5.8.
# Les avertissements 4456 a 4459 sont des erreurs dans Unreal, donc ici aussi.
$cl = 'cl /nologo /MP /std:c++20 /utf-8 /O2 /W4 /WX /we4456 /we4457 /we4458 /we4459 /EHsc /DOFFROADSIM_API= ' +
	'/I Source\OffroadSim\Public /I Source\OffroadSim\Private Tests\SimTests.cpp ' +
	'Source\OffroadSim\Private\Items.cpp Source\OffroadSim\Private\Inventory.cpp Source\OffroadSim\Private\Soil.cpp Source\OffroadSim\Private\Weather.cpp Source\OffroadSim\Private\Daylight.cpp Source\OffroadSim\Private\Water.cpp Source\OffroadSim\Private\GroundField.cpp ' +
	'Source\OffroadSim\Private\EngineBuild.cpp Source\OffroadSim\Private\JeepParts.cpp Source\OffroadSim\Private\JeepDrive.cpp Source\OffroadSim\Private\Link.cpp Source\OffroadSim\Private\Save.cpp Source\OffroadSim\Private\Spray.cpp Source\OffroadSim\Private\Pools.cpp Source\OffroadSim\Private\World.cpp ' +
	'/Fo:Intermediate\Tests\ /Fe:Intermediate\Tests\SimTests.exe'
$bat = Join-Path $out 'build.bat'
Set-Content -Path $bat -Encoding Default -Value @"
@echo off
cd /d "$root"
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "$vcvars" $want >nul || exit /b 1
$cl
"@

& cmd.exe /c "`"$bat`""
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
[Console]::OutputEncoding = [Text.Encoding]::UTF8
& (Join-Path $out 'SimTests.exe') @args   # un nom d'essai : celui-la seulement
exit $LASTEXITCODE
