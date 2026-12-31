#!/bin/sh
# Fabrique la carte du jeu : Monde/anniviers.bin et Monde/couleurs.jpg (environ une minute).
# Il faut d'abord les fichiers de Tools/download-relief.sh.
cd "$(dirname "$0")/.." || exit 1
work=Intermediate/Monde; mkdir -p "$work"
[ "$work/photo.raw" -nt Tools/photos.ps1 ] || powershell.exe -NoProfile -ExecutionPolicy Bypass -File Tools/photos.ps1 | tr -d '\r' &
rm -f "$work/WorldPrep.exe"
sh Tools/compile.sh "$work/WorldPrep.exe" Tools/WorldPrep.cpp Source/OffroadSim/Private/World.cpp || exit 1
wait
"./$work/WorldPrep.exe" || exit 1
powershell.exe -NoProfile -Command "
Add-Type -AssemblyName System.Drawing
\$from = [Drawing.Image]::FromFile((Resolve-Path '$work/couleurs.bmp'))
\$kind = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
\$how = New-Object Drawing.Imaging.EncoderParameters 1
\$how.Param[0] = New-Object Drawing.Imaging.EncoderParameter ([Drawing.Imaging.Encoder]::Quality), ([long]90)
\$from.Save((Join-Path (Get-Location) 'Monde/couleurs.jpg'), \$kind, \$how); \$from.Dispose()"
rm -f "$work/couleurs.bmp"
ls -la Monde/anniviers.bin Monde/couleurs.jpg
sh Tools/make-chemins.sh   # la hauteur des sentiers et des bisses vient de la carte
