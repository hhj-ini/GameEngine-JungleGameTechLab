# Fab 'High Velocity Blood Spatter' 3 sets -> RGBA PNG (base color + opacity), cropped to the painted area.
param(
    [string]$Library = 'C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\FabLibrary',
    [int]$Size = 1024
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class BloodImage {
    static byte[] Read(Bitmap b) { var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        var p = new byte[d.Stride * b.Height]; Marshal.Copy(d.Scan0, p, 0, p.Length); b.UnlockBits(d); return p; }
    static Bitmap Scale(Image source, Rectangle area, int size) { var b = new Bitmap(size, size, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(b)) using (var a = new ImageAttributes()) { g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
            a.SetWrapMode(System.Drawing.Drawing2D.WrapMode.TileFlipXY); g.DrawImage(source, new Rectangle(0, 0, size, size), area.X, area.Y, area.Width, area.Height, GraphicsUnit.Pixel, a); }
        return b; }
    public static string Make(string color, string opacity, string target, int size) {
        using (var c = new Bitmap(color)) using (var o = new Bitmap(opacity)) {
            var mask = Read(o); int left = o.Width, top = o.Height, right = 0, bottom = 0;
            for (int y = 0; y < o.Height; y++) for (int x = 0; x < o.Width; x++) if (mask[(y * o.Width + x) * 4 + 2] > 24) {
                left = Math.Min(left, x); right = Math.Max(right, x); top = Math.Min(top, y); bottom = Math.Max(bottom, y); }
            var area = new Rectangle(left, top, right - left + 1, bottom - top + 1);
            using (var sc = Scale(c, area, size)) using (var so = Scale(o, area, size)) {
                var rgb = Read(sc); var a = Read(so);
                for (int i = 0; i < rgb.Length; i += 4) rgb[i + 3] = a[i + 2] <= 6 ? (byte)0 : a[i + 2];
                using (var result = new Bitmap(size, size, PixelFormat.Format32bppArgb)) {
                    var d = result.LockBits(new Rectangle(0, 0, size, size), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                    Marshal.Copy(rgb, 0, d.Scan0, rgb.Length); result.UnlockBits(d); result.Save(target, ImageFormat.Png); } }
            return area.Width + " " + area.Height; } }
}
"@
$target = Join-Path $PSScriptRoot '..\Content\Textures\Blood'
New-Item -ItemType Directory -Force $target | Out-Null
$sets = @(@('A', 'a63636c8', 'sfhuaivp'), @('B', 'c2f678f6', 'se1sfhkp'), @('C', 'f70080f3', 'se1kfffp'))
foreach ($set in $sets) {
    $name, $folder, $id = $set
    $base = Join-Path $Library "High_Velocity_Blood_Spatter-$folder\texture-set\mid\high_velocity_blood_spat_extracted\High_Velocity_Blood_Spatter_${id}_2K"
    $area = [BloodImage]::Make("${base}_BaseColor.jpg", "${base}_Opacity.jpg", (Join-Path (Resolve-Path $target) "Blood_$name.png"), $Size)
    "$name painted area $area"
}
