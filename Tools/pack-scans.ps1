# Range les scans de sols dans deux images par couche : couleur + hauteur, puis pente + rugosite + creux.
# L'ordre des couches est celui de Tools/make_styles.py.
$root = Split-Path $PSScriptRoot -Parent
$to = Join-Path $root 'Intermediate\Couches'
New-Item -ItemType Directory -Force $to | Out-Null
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Couche {
	static byte[] Lire(string path, int side) {
		using (var from = new Bitmap(path)) using (var b = new Bitmap(side, side, PixelFormat.Format32bppArgb)) {
			using (var g = Graphics.FromImage(b)) { g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = System.Drawing.Drawing2D.PixelOffsetMode.Half; g.DrawImage(from, 0, 0, side, side); }
			var d = b.LockBits(new Rectangle(0, 0, side, side), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
			var o = new byte[side * side * 4]; Marshal.Copy(d.Scan0, o, 0, o.Length); b.UnlockBits(d); return o;
		}
	}
	static void Ecrire(byte[] p, int side, string path) {
		using (var b = new Bitmap(side, side, PixelFormat.Format32bppArgb)) {
			var d = b.LockBits(new Rectangle(0, 0, side, side), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
			Marshal.Copy(p, 0, d.Scan0, p.Length); b.UnlockBits(d); b.Save(path, ImageFormat.Png);
		}
	}
	public static void Ranger(string diff, string nor, string arm, string disp, string outColor, string outRelief) {
		const int S = 2048;
		byte[] c = Lire(diff, S), n = Lire(nor, S), a = Lire(arm, S), h = Lire(disp, S), r = new byte[S * S * 4];
		// Hauteur etalee de 0 a 255, sans les 1 % extremes : le melange des sols en depend.
		var count = new int[256]; for (int i = 0; i < h.Length; i += 4) count[h[i]]++;
		int lo = 0, hi = 255, sum = 0; while (sum < S * S / 100) sum += count[lo++]; sum = 0; while (sum < S * S / 100) sum += count[hi--];
		for (int i = 0; i < c.Length; i += 4) {
			c[i + 3] = (byte)Math.Max(1, Math.Min(255, (h[i] - lo) * 255 / Math.Max(1, hi - lo)));
			r[i + 2] = n[i + 2]; r[i + 1] = n[i + 1]; r[i] = a[i + 1]; r[i + 3] = (byte)Math.Max((byte)1, a[i + 2]);
		}
		Ecrire(c, S, outColor); Ecrire(r, S, outRelief);
	}
}
'@
$layers = 'leafy_grass', 'grass_path_2', 'rocks_ground_02', 'gray_rocks', 'rock_face_03', 'snow_02', 'forrest_ground_01', 'rocky_trail', 'aerial_grass_rock', 'cliff_side', 'rustic_stone_wall', 'raw_plank_wall', 'roof_slates_02'
for ($i = 0; $i -lt $layers.Count; $i++) {
	$from = Join-Path $root "Decor\Source\$($layers[$i])"
	$find = { param($what) (Get-ChildItem $from | Where-Object Name -match $what | Select-Object -First 1).FullName }
	[Couche]::Ranger((& $find '_(diff|col)_'), (& $find '_nor_dx_'), (& $find '_arm_'), (& $find '_(disp|height)_'), (Join-Path $to ('c_{0:00}.png' -f $i)), (Join-Path $to ('r_{0:00}.png' -f $i)))
	"couche $i : $($layers[$i])"
}
