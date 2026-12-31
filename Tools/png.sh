#!/bin/sh
# Convertit une image BMP en PNG : Tools/png.sh fichier.bmp
powershell.exe -NoProfile -Command "Add-Type -AssemblyName System.Drawing; \$b=[Drawing.Image]::FromFile('$(cygpath -w "$(realpath "$1")")'); \$b.Save('$(cygpath -w "$(realpath "$1")" | sed 's/bmp$/png/')',[Drawing.Imaging.ImageFormat]::Png); \$b.Dispose()"
