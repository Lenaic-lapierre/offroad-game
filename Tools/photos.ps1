# Assemble les photos aeriennes de Monde/Source/photos en une seule image brute, 2 m par pixel.
$root = Split-Path $PSScriptRoot -Parent
Add-Type -AssemblyName PresentationCore, WindowsBase
$wide = 18 * 500; $high = 23 * 500
$all = New-Object byte[] ($wide * $high * 3)
$tile = New-Object byte[] (500 * 500 * 3)
$good = 0
foreach ($file in Get-ChildItem (Join-Path $root 'Monde\Source\photos') -Filter *.tif) {
	if ($file.Name -notmatch '_(\d{4})-(\d{4})_') { continue }
	$column = [int]$Matches[1] - 2605; $row = 22 - ([int]$Matches[2] - 1097)
	if ($column -lt 0 -or $column -gt 17 -or $row -lt 0 -or $row -gt 22) { continue }
	$stream = [IO.File]::OpenRead($file.FullName)
	try {
		$frame = [Windows.Media.Imaging.BitmapDecoder]::Create($stream, 'PreservePixelFormat', 'OnLoad').Frames[0]
		if ($frame.PixelWidth -ne 500 -or $frame.PixelHeight -ne 500) { "TAILLE INATTENDUE : $($file.Name)"; continue }
		$plain = New-Object Windows.Media.Imaging.FormatConvertedBitmap $frame, ([Windows.Media.PixelFormats]::Bgr24), $null, 0
		$plain.CopyPixels($tile, 1500, 0)
	} finally { $stream.Dispose() }
	for ($y = 0; $y -lt 500; $y++) { [Buffer]::BlockCopy($tile, $y * 1500, $all, (($row * 500 + $y) * $wide + $column * 500) * 3, 1500) }
	$good++
}
New-Item -ItemType Directory -Force (Join-Path $root 'Intermediate\Monde') | Out-Null
[IO.File]::WriteAllBytes((Join-Path $root 'Intermediate\Monde\photo.raw'), $all)
"$good photos assemblees"
