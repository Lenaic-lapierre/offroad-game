# Prepare le jeu pour un ami qui a installe Unreal Engine 5.8 : ni Visual Studio, ni compilation chez lui.
#   Tools\pour-un-ami.ps1
# Fabrique Envois\offroad-game.zip. Il le decompresse, puis double-clique sur Jouer.cmd.
# A refaire et a renvoyer apres chaque changement du jeu : a deux, il faut exactement la meme version.
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'Envois'
$zip = Join-Path $out 'offroad-game.zip'
$modules = Join-Path $root 'Binaries\Win64\UnrealEditor.modules'
if (-not (Test-Path $modules)) { 'Compile d''abord le jeu : sh Tests/build-unreal.sh'; exit 1 }
$built = (Get-Item (Join-Path $root 'Binaries\Win64\UnrealEditor-Offroad.dll')).LastWriteTime
$newer = Get-ChildItem (Join-Path $root 'Source') -Recurse -File | Where-Object LastWriteTime -gt $built
if ($newer) { "Le code a change depuis la derniere compilation ($($newer[0].Name)...). Compile d'abord : sh Tests/build-unreal.sh"; exit 1 }

# Seulement ce qui sert a jouer : pas de code, pas de reglages personnels, pas de journaux.
$files = @('Offroad.uproject', 'Jouer.cmd') + @(
	# La grande carte : exactement la meme des deux cotes.
	foreach ($map in 'anniviers.bin', 'couleurs.jpg') { if (-not (Test-Path (Join-Path $root "Monde\$map"))) { throw "Il manque Monde\$map : sh Tools/make-world.sh" }; "Monde\$map" }
	$(if (-not (Test-Path (Join-Path $root 'Monde\chemins.bin'))) { throw 'Il manque Monde\chemins.bin : sh Tools/make-chemins.sh' }; 'Monde\chemins.bin')
	foreach ($folder in 'Config', 'Content', 'Sons\Prets') { Get-ChildItem (Join-Path $root $folder) -Recurse -File | Where-Object FullName -notmatch 'Content.(Developers|Collections)' | ForEach-Object { $_.FullName.Substring($root.Length + 1) } }
	Get-ChildItem (Join-Path $root 'Binaries\Win64') -File | Where-Object Extension -ne '.pdb' | ForEach-Object { $_.FullName.Substring($root.Length + 1) }
)
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (Test-Path $zip) { Remove-Item $zip }
$archive = [IO.Compression.ZipFile]::Open($zip, 'Create')
try { foreach ($file in $files) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $root $file), 'offroad-game/' + $file.Replace('\', '/')) } }
finally { $archive.Dispose() }
'{0} fichiers, {1:0} Mo : {2}' -f $files.Count, ((Get-Item $zip).Length / 1MB), $zip
