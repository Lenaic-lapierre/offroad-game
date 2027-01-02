# Ouvre deux jeux cote a cote sur ce PC, pour essayer le jeu a deux sans ami.
#   Tools\deux-fenetres.ps1
# A gauche, la partie s'ouvre toute seule ; a droite, le deuxieme joueur la rejoint.
# Un clic dans une fenetre donne le clavier a ce joueur. Alt+F4 ferme une fenetre.
# Les deux jeux ne se parlent qu'a l'interieur du PC (127.0.0.1) : Windows ne demande rien.
param([int]$Width = 940, [int]$Height = 640)

$root = Split-Path $PSScriptRoot -Parent
$engine = (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.8'
if (-not $engine) { $engine = (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8').InstalledDirectory }
$editor = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor.exe'
$common = "`"$root\Offroad.uproject`" -game -windowed -ResX=$Width -ResY=$Height -WinY=60 -MULTIHOME=127.0.0.1"
Start-Process $editor "$common -WinX=5 -OffroadOuvrir -log=deux-fenetres-1.log"
Start-Process $editor "$common -WinX=$($Width + 20) -OffroadRejoindre=127.0.0.1 -log=deux-fenetres-2.log"
'Deux fenetres arrivent. La deuxieme rejoint la premiere au bout de quelques secondes.'
