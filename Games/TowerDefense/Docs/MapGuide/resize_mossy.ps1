# Fab 'Mossy Stone' 8K textures -> 1024px copies for the four landscape layers.
param(
    [string]$Source = 'C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\FabLibrary\Mossy_Stone-01785134\texture-set\raw\mossy_stone_tk4eaafr_8k_extracted',
    [int]$Size = 1024
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$target = Join-Path $PSScriptRoot '..\..\Content\Textures\MossyStone'
New-Item -ItemType Directory -Force $target | Out-Null

# Each row: output name, saturation, red gain, green gain, blue gain
$layers = @(
    @('Grass', 1.15, 0.85, 1.05, 0.90),
    @('Dirt', 0.55, 1.35, 1.12, 0.85),
    @('Rock', 0.20, 0.92, 0.90, 0.92),
    @('Sand', 0.35, 1.75, 1.68, 1.45)
)

function Save-Scaled($image, $path, $matrix) {
    $bitmap = New-Object System.Drawing.Bitmap $Size, $Size, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.InterpolationMode = 'HighQualityBicubic'
    $attributes = New-Object System.Drawing.Imaging.ImageAttributes
    $attributes.SetWrapMode([System.Drawing.Drawing2D.WrapMode]::TileFlipXY)
    if ($matrix) { $attributes.SetColorMatrix($matrix) }
    $area = New-Object System.Drawing.Rectangle 0, 0, $Size, $Size
    $graphics.DrawImage($image, $area, 0, 0, $image.Width, $image.Height, 'Pixel', $attributes)
    $codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
    $options = New-Object System.Drawing.Imaging.EncoderParameters 1
    $options.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), ([long]92)
    $bitmap.Save($path, $codec, $options)
    $graphics.Dispose(); $bitmap.Dispose()
}

$color = [System.Drawing.Image]::FromFile((Join-Path $Source 'Mossy_Stone_tk4eaafr_8K_BaseColor.jpg'))
foreach ($layer in $layers) {
    $name, $s, $r, $g, $b = $layer
    $lr = 0.30 * (1 - $s); $lg = 0.59 * (1 - $s); $lb = 0.11 * (1 - $s)
    $matrix = New-Object System.Drawing.Imaging.ColorMatrix
    $matrix.Matrix00 = ($lr + $s) * $r; $matrix.Matrix01 = $lr * $g; $matrix.Matrix02 = $lr * $b
    $matrix.Matrix10 = $lg * $r; $matrix.Matrix11 = ($lg + $s) * $g; $matrix.Matrix12 = $lg * $b
    $matrix.Matrix20 = $lb * $r; $matrix.Matrix21 = $lb * $g; $matrix.Matrix22 = ($lb + $s) * $b
    Save-Scaled $color (Join-Path $target "${name}_BaseColor.jpg") $matrix
}
$color.Dispose()

$normal = [System.Drawing.Image]::FromFile((Join-Path $Source 'Mossy_Stone_tk4eaafr_8K_Normal.jpg'))
Save-Scaled $normal (Join-Path $target 'Normal.jpg') $null
$normal.Dispose()
Get-ChildItem $target | Select-Object Name, Length
