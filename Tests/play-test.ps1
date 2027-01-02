# Joue les essais automatiques en genant le moins possible le reste du PC.
#   Tests\play-test.ps1                     logique et physique, sans carte graphique
#   Tests\play-test.ps1 -Images             avec captures d'ecran (utilise la carte graphique)
#   Tests\play-test.ps1 -Images -Adapter 1  captures sur la deuxieme puce graphique, la carte reste libre
#   Tests\play-test.ps1 -Parts garage       une seule partie : quete, boue, garage, montee, virage, commandes, sol, gue, paysage, son, bloc, reglages, relais, inviter, planche, voyage, vol, partie, reprise, ancienne, depart, piste, sentiers, effets, tonneaux, flaques, beton, bisses, style, voiture (la carrosserie en images), peinture, pieces
param([string[]]$Parts = @('quete', 'boue', 'garage', 'montee', 'virage', 'commandes', 'sol', 'gue', 'paysage', 'son', 'bloc', 'reglages', 'relais', 'inviter', 'planche', 'voyage', 'vol', 'partie', 'reprise', 'ancienne', 'depart', 'piste', 'sentiers', 'effets', 'tonneaux', 'flaques', 'beton', 'bisses', 'nuit', 'brume', 'torrents', 'peinture', 'pieces'), [switch]$Images, [int]$Adapter = -1, [int]$Height = 540, [int]$Together = 0, [string]$Views = '', [string]$Style = '', [switch]$Uncapped, [string]$More = '', [string]$Tag = '')   # Tag : pour lancer deux fois la meme partie en meme temps, chacune son journal

$root = Split-Path $PSScriptRoot -Parent
$Parts = @($Parts -split ",")   # "a,b" arrive en un seul morceau depuis un autre terminal
$engine = (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.8'
if (-not $engine) { $engine = (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8').InstalledDirectory }
$editor = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$failed = $false

# Trois parties a la fois sur la moitie du processeur si le PC est libre, deux sur un tiers si un jeu tourne.
# Une seule s'il y a des images a calculer ou si la memoire manque.
$free = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
$playing = [bool](Get-Process aces, UnrealEditor -ErrorAction SilentlyContinue)
if ($Together -lt 1) { $Together = if ($playing -or $free -lt 14) { 2 } else { 3 } }
if ($Images -or $free -lt 9) { $Together = 1 }
$cores = if ($Together -gt 2) { 0x3F } else { 0xF }

function Start-Part([string]$part) {
	$log = Join-Path $root "Saved\Logs\essai-$part$Tag.log"
	if (Test-Path $log) { Remove-Item $log }
	# Images : cadence limitee et petite taille, pour laisser la carte graphique aux autres.
	# Le panneau de reglages n'existe qu'a l'image : toujours dessine, sur la puce du processeur.
	$draw = $Images -or $part -in 'reglages', 'inviter'
	# Sans puce visible dans Windows, l'adaptateur 1 est un dessin sans carte, cent fois trop lent : on prend la carte.
	$second = @(Get-CimInstance Win32_VideoController).Count -gt 1
	$chip = if ($Adapter -lt 0 -and -not $Images) { [int]$second } else { $Adapter }
	$render = if ($draw) { '-RenderOffscreen -Windowed -ExecCmds="t.MaxFPS 15"' + " -ResX=$([int]($Height * 16 / 9)) -ResY=$Height" } else { '-nullrhi -benchmark -fps=60' }
	if ($draw -and $chip -ge 0) { $render += " -dpcvars=r.GraphicsAdapter=$chip" }
	# Le son se calcule en temps reel, et reste muet : rien ne sort des haut-parleurs.
	$audio = if ($part -in 'son', 'reglages') { '-muteaudio' } else { '-nosound' }
	if ($part -eq 'son' -and -not $Images) { $render = '-nullrhi -ExecCmds="t.MaxFPS 60"' }
	# Ne parler qu'a l'interieur du PC : sinon Windows demanderait l'accord du pare-feu.
	if ($part -eq 'inviter') { $render += ' -MULTIHOME=127.0.0.1 -OffroadPort=7795' }
	$arguments = "`"$root\Offroad.uproject`" -game -OffroadTest=$part $render -unattended -nosplash $audio -log=essai-$part$Tag.log"
	# La sauvegarde : jamais celle du joueur, toujours un dossier d'essai. « reprise » relance le jeu apres « partie ».
	if ($part -in 'partie', 'reprise', 'ancienne') {
		$folder = if ($part -eq 'ancienne') { 'essai-ancienne' } else { 'essai-partie' }
		$arguments += " -OffroadPartie=$folder"
		$folder = Join-Path $root "Saved\$folder"
		if ($part -ne 'reprise' -and (Test-Path $folder)) { Remove-Item $folder -Recurse }
		if ($part -eq 'ancienne') {
			New-Item -ItemType Directory -Force $folder | Out-Null
			Copy-Item (Join-Path $root 'Tests\Parties\partie-1.sav') (Join-Path $folder 'partie.sav')
			Set-Content (Join-Path $folder 'etape.txt') 9
		}
	}
	# La conduite se mesure sur un terrain d'essai, toujours le meme. Les autres parties jouent la vraie carte.
	if ($part -notin 'voyage', 'vol', 'partie', 'reprise', 'ancienne', 'depart', 'piste', 'sentiers', 'effets', 'tonneaux', 'flaques', 'beton', 'bisses', 'nuit', 'brume', 'torrents', 'style', 'reglages', 'voiture', 'pieces') { $arguments += ' -OffroadTerrainEssai' }
	if ($Views) { $arguments += " -OffroadViews=$Views" }
	if ($More) { $arguments += " $More" }
	# Mesurer la fluidite : sans limite, a la taille de l'ecran.
	if ($Uncapped) { $arguments = $arguments.Replace('t.MaxFPS 15', 't.MaxFPS 0') + ' -ForceRes -OffroadViteMesure' }
	if ($Style) { $arguments += " -OffroadStyle=$Style" }
	$game = Start-Process $editor $arguments -PassThru -WindowStyle Hidden
	$game.PriorityClass = 'Idle'
	$game.ProcessorAffinity = $cores
	[pscustomobject]@{ Part = $part; Log = $log; Game = $game; Watch = [Diagnostics.Stopwatch]::StartNew() }
}

function Show-Part($run) {
	"=== $($run.Part) ($([math]::Round($run.Watch.Elapsed.TotalSeconds)) s)"
	$lines = if (Test-Path $run.Log) { Get-Content $run.Log -Encoding UTF8 } else { @() }
	$lines | Where-Object { $_ -match 'ESSAI :|LogOffroad: (Error|Warning)|Fatal error|Failed to compile Material|Assertion failed|Ensure condition' } |
		ForEach-Object { $_ -replace '^\[[^\]]*\]\[[^\]]*\]', '' -replace '^LogOffroad: Display: ESSAI : ', '' }
	if (-not ($lines -match 'ESSAI : fin, 0 echec')) { $script:failed = $true }
}

# L'essai tape une adresse de ce PC dans le jeu : celle du joueur est remise en place a la fin.
$addressFile = Join-Path $root 'Saved\derniere-adresse.txt'
$address = if (Test-Path $addressFile) { [IO.File]::ReadAllText($addressFile) } else { '' }
function Restore-Address {
	if ($address -and -not $address.StartsWith('127.')) { [IO.File]::WriteAllText($addressFile, $address) }
	elseif (Test-Path $addressFile) { Remove-Item $addressFile }
}

$waiting = [Collections.Generic.Queue[string]]::new([string[]]$Parts)
$running = @()
while ($waiting.Count -or $running.Count) {
	while ($waiting.Count -and $running.Count -lt $Together -and -not ($waiting.Peek() -eq 'reprise' -and $running.Part -contains 'partie')) { $running += Start-Part $waiting.Dequeue() }
	Start-Sleep -Milliseconds 300
	foreach ($run in $running) {
		if (-not $run.Game.HasExited -and $run.Watch.Elapsed.TotalSeconds -gt 420) { $run.Game.Kill(); $run.Game.WaitForExit(); "=== $($run.Part) : arrete, trop long" }
		if ($run.Game.HasExited) { Show-Part $run }
	}
	$running = @($running | Where-Object { -not $_.Game.HasExited })
}
Restore-Address
if ($failed) { exit 1 }
