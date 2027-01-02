# Deux jeux sur ce PC, comme deux amis : ouvrir, rejoindre, monter a deux, conduire chacun son tour au clavier.
# Verifie que la jeep, le sol et les personnages sont les memes dans les deux jeux.
#   Tests\two-test.ps1                                connexion parfaite
#   Tests\two-test.ps1 -Lag 75 -Jitter 30 -Loss 5     mauvaise connexion : retard en ms dans chaque sens, irregularite, % de paquets perdus
#   Tests\two-test.ps1 -Leave                         l'invite quitte la partie pendant qu'il conduit
#   Tests\two-test.ps1 -Close                         l'hote ferme sa partie pendant que l'invite conduit
#   Tests\two-test.ps1 -Things                        objets, coffre, toit, pieces, pont, cric et chaine en commun
#   Tests\two-test.ps1 -Images invite                 captures de ce que voit l'invite (ou hote), dans Saved\Screenshots, sur la puce AMD
#   Tests\two-test.ps1 -Far                           le meme essai pres du glacier de Zinal, a 17 km du garage
#   -Name et -Port : pour en lancer deux en meme temps.
# Les deux jeux ne se parlent qu'a l'interieur du PC (127.0.0.1), sans image ni son. Environ une minute et demie.
param([int]$Lag = 0, [int]$Jitter = 0, [int]$Loss = 0, [int]$Port = 7787, [string]$Name = 'deux', [switch]$Leave, [switch]$Close, [switch]$Things, [switch]$Far, [ValidateSet('', 'hote', 'invite')][string]$Images = '')

$root = Split-Path $PSScriptRoot -Parent
$engine = (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.8'
if (-not $engine) { $engine = (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8').InstalledDirectory }
$editor = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$logs = Join-Path $root 'Saved\Logs'
foreach ($side in 'hote', 'invite') { Remove-Item "$logs\$Name-$side.log", "$logs\$Name-$side.csv", "$logs\$Name-depart.txt" -ErrorAction SilentlyContinue }

$least = if ($Leave -or $Things) { 1 } else { 2 }   # comparaisons du sol attendues de chaque cote
$bad = if ($Lag -or $Loss) { "-PktLag=$Lag -PktLagVariance=$Jitter -PktLoss=$Loss" } else { '' }
if ($Leave) { $bad += ' -OffroadPairLeave' }
if ($Close) { $bad += ' -OffroadPairClose' }
if ($Things) { $bad += ' -OffroadPairThings -OffroadPlacePieces' }
if ($Far) { $bad += ' -OffroadPairFar' } else { $bad += ' -OffroadTerrainEssai' }
if ($Images) { $bad += ' -OffroadPairSlow' }
function Start-Side([string]$side) {
	$draw = if ($Images -eq $side) { '-OffroadPairImages -RenderOffscreen -Windowed -ResX=960 -ResY=540 -dpcvars=r.GraphicsAdapter=1 -ExecCmds="t.MaxFPS 20"' } else { '-nullrhi -ExecCmds="t.MaxFPS 60"' }
	# En temps reel : le reseau d'Unreal compte en vraies secondes.
	$arguments = "`"$root\Offroad.uproject`" -game -OffroadPair=$side -OffroadPairName=$Name -OffroadPort=$Port -MULTIHOME=127.0.0.1 $draw -nosound -unattended -nosplash $bad -log=$Name-$side.log"
	$game = Start-Process $editor $arguments -PassThru -WindowStyle Hidden
	$game.PriorityClass = 'BelowNormal'
	$game.ProcessorAffinity = 0x3F
	$game
}
function Find-Line([string]$side, [string]$text) {
	(Test-Path "$logs\$Name-$side.log") -and [bool](Select-String -Path "$logs\$Name-$side.log" -Pattern $text -SimpleMatch -Quiet)
}

# L'essai tape une adresse de ce PC dans le jeu : celle du joueur est remise en place a la fin.
$addressFile = Join-Path $root 'Saved\derniere-adresse.txt'
$address = if (Test-Path $addressFile) { [IO.File]::ReadAllText($addressFile) } else { '' }
function Restore-Address {
	if ($address -and -not $address.StartsWith('127.')) { [IO.File]::WriteAllText($addressFile, $address) }
	elseif (Test-Path $addressFile) { Remove-Item $addressFile }
}

$watch = [Diagnostics.Stopwatch]::StartNew()
$games = @(Start-Side 'hote')
while (-not (Find-Line 'hote' 'Partie ouverte') -and -not $games[0].HasExited -and $watch.Elapsed.TotalSeconds -lt 90) { Start-Sleep -Milliseconds 300 }
$games += Start-Side 'invite'
while (($games | Where-Object { -not $_.HasExited }) -and $watch.Elapsed.TotalSeconds -lt 200) { Start-Sleep -Milliseconds 300 }
foreach ($game in $games) { if (-not $game.HasExited) { $game.Kill(); 'arrete, trop long' } }
Restore-Address

$failed = $false
$places = @{}
"=== Retard $Lag ms (+/- $Jitter), $Loss % de pertes ($([math]::Round($watch.Elapsed.TotalSeconds)) s)"
foreach ($side in 'hote', 'invite') {
	"--- $side"
	$lines = if (Test-Path "$logs\$Name-$side.log") { Get-Content "$logs\$Name-$side.log" -Encoding UTF8 } else { @() }
	$lines | Where-Object { $_ -match 'A DEUX :|LogOffroad: (Error|Warning)|Fatal error|Assertion failed|Ensure condition|LogNet: (Warning|Error)' } | Where-Object { $_ -notmatch 'A DEUX : (objets|empreinte)' } | Select-Object -First 60 |
		ForEach-Object { $_ -replace '^\[[^\]]*\]\[[^\]]*\]', '' -replace '^LogOffroad: Display: A DEUX : ', '' }
	$sum = $lines | Select-String 'sol compare (\d+) fois, (\d+) different' | Select-Object -First 1
	if ($lines -match 'A DEUX : ECHEC') { $failed = $true }
	foreach ($line in ($lines -match 'A DEUX : place joueur')) {
		if ($line -match 'joueur (\d) monde (\S+) (\S+) (\S+) jeep (\S+) (\S+) (\S+)') { $places["$side$($Matches[1])"] = @(2..7 | ForEach-Object { [double]::Parse($Matches[$_], [Globalization.CultureInfo]::InvariantCulture) }) }
	}
	if ($Close) { if (-not ($lines -match 'A DEUX : fin, 0 echec')) { $failed = $true; 'ECHEC : pas de fin' }; continue }
	if (-not ($lines -match 'A DEUX : fin') -or -not $sum -or [int]$sum.Matches[0].Groups[1].Value -lt $least -or [int]$sum.Matches[0].Groups[2].Value -gt 0) { $failed = $true; 'ECHEC : pas de fin, trop peu de comparaisons, ou sol different' }
}

if ($Close) { if ($failed) { 'RESULTAT : ECHEC'; exit 1 }; 'RESULTAT : chacun rejoue seul'; exit 0 }

if ($Things) {
	# Au debut, a la fin, puis apres le depart de l'invite : memes objets des deux cotes, aucun perdu, aucun en double.
	function Read-Things([string]$side) {
		$notes = @(); $now = $null
		foreach ($line in (Get-Content "$logs\$Name-$side.log" -Encoding UTF8)) {
			if ($line -match 'A DEUX : objets (\S+) :(.*)$') { if ($Matches[1] -eq 'sol') { $now = @{}; $notes += $now }; $now[$Matches[1]] = $Matches[2].Trim() }
			elseif ($line -match 'A DEUX : empreinte (.*)$') { $now['empreinte'] = $Matches[1] }
		}
		, $notes
	}
	$here = Read-Things 'hote'; $there = Read-Things 'invite'
	if ($here.Count -ne 3 -or $there.Count -ne 2) { "ECHEC : releves incomplets ($($here.Count) et $($there.Count))"; $failed = $true }
	else {
		$start = $null
		foreach ($n in 0, 1, 2) {
			$all = @(); foreach ($k in 'sol', 'jeep', 'etabli', 'joueur1', 'joueur2') { if ($here[$n][$k]) { $all += $here[$n][$k] -split ' ' } }
			$all = @($all | Sort-Object); $twice = @($all | Group-Object | Where-Object Count -gt 1)
			if ($null -eq $start) { $start = $all }
			$gone = @(Compare-Object $start $all)
			"releve $($n + 1) : $($all.Count) objets, $($twice.Count) en double, $($gone.Count) de difference avec le debut"
			if ($twice.Count -or $gone.Count) { $failed = $true; "ECHEC : $($twice.Name) $($gone | ForEach-Object { $_.SideIndicator + $_.InputObject })" }
			if ($n -lt 2) { foreach ($k in 'sol', 'jeep', 'etabli', 'joueur2', 'empreinte') { if ("$($here[$n][$k])" -ne "$($there[$n][$k])") { $failed = $true; "ECHEC : $k differe`n  hote   $($here[$n][$k])`n  invite $($there[$n][$k])" } } }
		}
	}
	if ($failed) { 'RESULTAT : ECHEC'; exit 1 }
	'RESULTAT : memes objets des deux cotes'; exit 0
}

# Chaque position montree, comparee a celle calculee par le conducteur au meme instant.
function Read-Trace([string]$side) {
	$rows = [Collections.Generic.List[double[]]]::new()
	if (Test-Path "$logs\$Name-$side.csv") {
		foreach ($line in [IO.File]::ReadAllLines("$logs\$Name-$side.csv")) { if ($line) { $rows.Add([double[]]($line -split ';' | ForEach-Object { [double]::Parse($_, [Globalization.CultureInfo]::InvariantCulture) })) } }
	}
	, $rows
}
$trace = @{ hote = (Read-Trace 'hote'); invite = (Read-Trace 'invite') }
"--- jeep montree, comparee a la jeep calculee"
foreach ($pair in @('invite', 'hote'), @('hote', 'invite')) {
	$seen = @($trace[$pair[0]] | Where-Object { $_[0] -eq 0 }); $real = @($trace[$pair[1]] | Where-Object { $_[0] -eq 1 })
	$off = [Collections.Generic.List[double]]::new(); $turn = 0.0; $jump = 0.0; $length = 0.0; $at = 0; $before = $null; $began = @{}
	foreach ($row in $seen) {
		while ($at -lt $real.Count - 2 -and ($real[$at + 1][1] -lt $row[1] -or ($real[$at + 1][1] -eq $row[1] -and $real[$at + 1][2] -le $row[2]))) { $at++ }
		$a = $real[$at]; $b = $real[$at + 1]
		if ($a -and $b -and $a[1] -eq $row[1] -and $b[1] -eq $row[1] -and $a[2] -le $row[2] -and $b[2] -ge $row[2]) {
			$u = ($row[2] - $a[2]) / [math]::Max(1e-6, $b[2] - $a[2]); $d = 0.0; $dot = 0.0
			for ($i = 4; $i -lt 7; $i++) { $e = $a[$i] + ($b[$i] - $a[$i]) * $u - $row[$i]; $d += $e * $e }
			for ($i = 7; $i -lt 11; $i++) { $dot += ($a[$i] + ($b[$i] - $a[$i]) * $u) * $row[$i] }
			$off.Add([math]::Sqrt($d) * 100)
			$turn = [math]::Max($turn, 2 * [math]::Acos([math]::Min(1.0, [math]::Abs($dot))) * 57.2958)
		}
		if (-not $began.ContainsKey($row[1])) { $began[$row[1]] = $row[3] }
		if ($before -and $before[1] -eq $row[1]) {
			$step = [math]::Sqrt([math]::Pow($row[4] - $before[4], 2) + [math]::Pow($row[5] - $before[5], 2)); $length += $step
			# La toute premiere demi-seconde, la jeep attend d'avoir assez de positions d'avance.
			if ($row[3] - $began[$row[1]] -gt 0.5) { $jump = [math]::Max($jump, [math]::Abs($step - $row[11] * ($row[3] - $before[3])) * 100) }
		}
		$before = $row
	}
	if ($off.Count -lt 200) { "ECHEC : $($pair[0]) n'a que $($off.Count) positions comparables"; $failed = $true; continue }
	# Quand le PC est charge, les images sont irregulieres et la jeep saccade deja chez le conducteur : seul compte ce que le reseau ajoute.
	$own = 0.0; $before = $null
	foreach ($row in $real) {
		if ($before -and $before[1] -eq $row[1]) {
			$step = [math]::Sqrt([math]::Pow($row[4] - $before[4], 2) + [math]::Pow($row[5] - $before[5], 2) + [math]::Pow($row[6] - $before[6], 2))
			$own = [math]::Max($own, [math]::Abs($step - $row[11] * ($row[2] - $before[2])) * 100)
		}
		$before = $row
	}
	$sorted = $off.ToArray(); [Array]::Sort($sorted)
	$mean = ($off | Measure-Object -Average).Average; $most = $sorted[-1]; $p99 = $sorted[[int]($sorted.Length * 0.99) - 1]
	'{0} montre {1} positions sur {2:0} m : ecart moyen {3:0.00} cm, 99 % sous {4:0.0} cm, pire {5:0.0} cm et {6:0.0} degres, saccade au pire {7:0.0} cm (chez le conducteur lui-meme {8:0.0})' -f $pair[0], $off.Count, $length, $mean, $p99, $most, $turn, $jump, $own
	if ($mean -gt 0.5 -or $p99 -gt 2.5 -or $jump -gt [math]::Max(4.0, $own + 1.0) -or $length -lt 15) { $failed = $true; 'ECHEC : la jeep montree ne suit pas' }
}
# Chacun immobile : l'autre doit le voir au meme endroit. Le premier est debout sur la jeep, le second dans le garage.
if (-not $Leave) {
	foreach ($who in 1, 2) {
		$a = $places["hote$who"]; $b = $places["invite$who"]; $from = if ($who -eq 1) { 3 } else { 0 }
		if (-not $a -or -not $b) { "ECHEC : joueur $who absent d'un des jeux"; $failed = $true; continue }
		$gap = [math]::Sqrt((0..2 | ForEach-Object { [math]::Pow($a[$from + $_] - $b[$from + $_], 2) } | Measure-Object -Sum).Sum)
		"joueur $who, $(if ($who -eq 1) { 'debout sur la jeep' } else { "debout sur l'etabli" }) : $([math]::Round($gap, 1)) cm d'ecart entre les deux jeux"
		if ($gap -gt 5) { $failed = $true; 'ECHEC : pas au meme endroit' }
	}
}
if ($failed) { 'RESULTAT : ECHEC'; exit 1 }
'RESULTAT : identiques'
