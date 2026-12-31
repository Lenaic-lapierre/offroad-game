# Verifie les sons sans Unreal et sans rien jouer, et les ecrit dans Saved\Sons pour les ecouter.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'Intermediate\TestsSons'
New-Item -ItemType Directory -Force $out, (Join-Path $root 'Saved\Sons') | Out-Null
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$bat = Join-Path $out 'build.bat'
Set-Content -Path $bat -Encoding Default -Value @"
@echo off
cd /d "$root"
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "$(Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat')" -vcvars_ver=14.50 >nul || exit /b 1
cl /nologo /MP /std:c++20 /utf-8 /O2 /W4 /WX /we4456 /we4457 /we4458 /we4459 /EHsc /DOFFROADSIM_API= /I Source\OffroadSim\Public Tests\SoundTests.cpp Source\OffroadSim\Private\Sound.cpp Source\OffroadSim\Private\SoundBank.cpp Source\OffroadSim\Private\SoundLevels.cpp /Fo:Intermediate\TestsSons\ /Fe:Intermediate\TestsSons\SoundTests.exe
"@
& cmd.exe /c "`"$bat`""
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Push-Location $root
try { & (Join-Path $out 'SoundTests.exe') } finally { Pop-Location }
exit $LASTEXITCODE
