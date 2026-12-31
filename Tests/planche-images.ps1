# Assemble des captures en planches, pour tout regarder d'un coup.
#   Tests\planche-images.ps1 -Filter 'voyage_*' [-PerSheet 6] [-Copy]
param([string]$Filter = 'voyage_*', [int]$PerSheet = 6, [int]$Wide = 760)
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent
$from = Join-Path $root 'Saved\CopieEssai\Saved\Screenshots\WindowsEditor'
$files = @(Get-ChildItem $from -Filter "$Filter.png" | Sort-Object Name)
$to = Join-Path $root 'Intermediate\Monde'
for ($s = 0; $s * $PerSheet -lt $files.Count; $s++) {
	$part = @($files | Select-Object -Skip ($s * $PerSheet) -First $PerSheet)
	$high = [int]($Wide * 9 / 16); $rows = [math]::Ceiling($part.Count / 2)
	$sheet = New-Object Drawing.Bitmap ($Wide * 2), ([int]($high * $rows))
	$draw = [Drawing.Graphics]::FromImage($sheet); $draw.InterpolationMode = 'HighQualityBicubic'
	$font = New-Object Drawing.Font 'Arial', 13
	for ($i = 0; $i -lt $part.Count; $i++) {
		$image = [Drawing.Image]::FromFile($part[$i].FullName)
		$x = ($i % 2) * $Wide; $y = [math]::Floor($i / 2) * $high
		$draw.DrawImage($image, $x, $y, $Wide, $high); $image.Dispose()
		$draw.DrawString($part[$i].BaseName, $font, [Drawing.Brushes]::Yellow, $x + 6, $y + 4)
	}
	$sheet.Save((Join-Path $to "planche_$s.png")); $draw.Dispose(); $sheet.Dispose()
}
"$($files.Count) images"
