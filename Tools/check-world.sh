#!/bin/sh
# Compare la carte du jeu aux photos aeriennes, endroit par endroit. Il faut d'abord Tools/make-world.sh.
# Resultat : Intermediate/Monde/comparaison.png, la photo a gauche et le jeu a droite.
cd "$(dirname "$0")/.." || exit 1
work=Intermediate/Monde; mkdir -p "$work"; rm -f "$work"/compare-*.bmp
sh Tools/compile.sh "$work/WorldCheck.exe" Tools/WorldCheck.cpp Source/OffroadSim/Private/World.cpp || exit 1
"./$work/WorldCheck.exe" || exit 1
powershell.exe -NoProfile -Command "
Add-Type -AssemblyName System.Drawing
\$files = @(Get-ChildItem '$work' -Filter compare-*.bmp | Sort-Object Name)
\$sheet = New-Object Drawing.Bitmap 1940, ([int](410 * [math]::Ceiling(\$files.Count / 2)))
\$draw = [Drawing.Graphics]::FromImage(\$sheet); \$font = New-Object Drawing.Font 'Arial', 14
for (\$i = 0; \$i -lt \$files.Count; \$i++) { \$image = [Drawing.Image]::FromFile(\$files[\$i].FullName); \$x = (\$i % 2) * 974; \$y = [math]::Floor(\$i / 2) * 410; \$draw.DrawImage(\$image, \$x, \$y, 966, 400); \$draw.DrawString(\$files[\$i].BaseName, \$font, [Drawing.Brushes]::Yellow, \$x + 5, \$y + 4); \$image.Dispose() }
\$sheet.Save((Join-Path (Get-Location) '$work/comparaison.png')); \$draw.Dispose(); \$sheet.Dispose()"
rm -f "$work"/compare-*.bmp
