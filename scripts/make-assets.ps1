# Generates the sample hero image, the Windows icon and the Linux app icon.
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $PSScriptRoot
$samples = Join-Path $root 'samples'
$res = Join-Path $root 'res'
New-Item -ItemType Directory -Force -Path $samples | Out-Null

function New-Canvas([int]$w, [int]$h) {
  $bmp = New-Object System.Drawing.Bitmap $w, $h
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = 'HighQuality'
  $g.TextRenderingHint = 'AntiAliasGridFit'
  $g.InterpolationMode = 'HighQualityBicubic'
  $rect = New-Object System.Drawing.Rectangle 0, 0, $w, $h
  $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
    $rect,
    [System.Drawing.Color]::FromArgb(255, 30, 41, 84),
    [System.Drawing.Color]::FromArgb(255, 88, 74, 214),
    35)
  $g.FillRectangle($brush, $rect)
  return @($bmp, $g)
}

function New-Badge([System.Drawing.Graphics]$g, [int]$x, [int]$y, [int]$size) {
  $rect = New-Object System.Drawing.Rectangle $x, $y, $size, $size
  $path = New-Object System.Drawing.Drawing2D.GraphicsPath
  $r = [int]($size * 0.22)
  $path.AddArc($rect.X, $rect.Y, $r * 2, $r * 2, 180, 90)
  $path.AddArc($rect.Right - $r * 2, $rect.Y, $r * 2, $r * 2, 270, 90)
  $path.AddArc($rect.Right - $r * 2, $rect.Bottom - $r * 2, $r * 2, $r * 2, 0, 90)
  $path.AddArc($rect.X, $rect.Bottom - $r * 2, $r * 2, $r * 2, 90, 90)
  $path.CloseFigure()
  $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
    $rect,
    [System.Drawing.Color]::FromArgb(255, 255, 255),
    [System.Drawing.Color]::FromArgb(255, 214, 226, 255),
    60)
  $g.FillPath($b, $path)
  $font = New-Object System.Drawing.Font(
    'Segoe UI', [float]($size * 0.58), [System.Drawing.FontStyle]::Bold,
    [System.Drawing.GraphicsUnit]::Pixel)
  $sf = New-Object System.Drawing.StringFormat
  $sf.Alignment = 'Center'
  $sf.LineAlignment = 'Center'
  $col = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 47, 66, 190))
  $g.DrawString('M', $font, $col, [System.Drawing.RectangleF]$rect, $sf)
}

# ---- square app icon (also used for the .ico and the Linux icon) ----------
function New-Icon([int]$size) {
  $pair = New-Canvas $size $size
  $bmp = $pair[0]
  $g = $pair[1]
  New-Badge $g 0 0 $size
  $g.Dispose()
  return $bmp
}

$icon256 = New-Icon 256
$icon256.Save((Join-Path $res 'Markdown-Author.png'),
  [System.Drawing.Imaging.ImageFormat]::Png)
$icon256.Dispose()

# ---- multi-resolution .ico -------------------------------------------------
$sizes = @(16, 24, 32, 48, 64, 128, 256)
$blobs = @()
foreach ($s in $sizes) {
  $ic = New-Icon $s
  $ms = New-Object System.IO.MemoryStream
  $ic.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
  $blobs += , ($ms.ToArray())
  $ms.Dispose()
  $ic.Dispose()
}
$fs = [System.IO.File]::Create((Join-Path $res 'app.ico'))
$bw = New-Object System.IO.BinaryWriter $fs
$bw.Write([uint16]0)
$bw.Write([uint16]1)
$bw.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
  $s = $sizes[$i]
  $len = $blobs[$i].Length
  $dim = if ($s -ge 256) { 0 } else { $s }
  $bw.Write([byte]$dim)
  $bw.Write([byte]$dim)
  $bw.Write([byte]0)
  $bw.Write([byte]0)
  $bw.Write([uint16]1)
  $bw.Write([uint16]32)
  $bw.Write([uint32]$len)
  $bw.Write([uint32]$offset)
  $offset += $len
}
foreach ($blob in $blobs) { $bw.Write($blob) }
$bw.Close()
$fs.Close()

# ---- wide hero image used by samples/demo.md -------------------------------
$w = 760
$h = 340
$pair = New-Canvas $w $h
$bmp = $pair[0]
$g = $pair[1]
New-Badge $g 44 96 148

$title = New-Object System.Drawing.Font(
  'Segoe UI', 54, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
$sub = New-Object System.Drawing.Font(
  'Segoe UI', 21, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
$white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
$soft = New-Object System.Drawing.SolidBrush(
  [System.Drawing.Color]::FromArgb(235, 198, 210, 255))
$g.DrawString('Markdown Author', $title, $white, 226, 118)
$g.DrawString('One native binary. No frameworks. No runtime.', $sub, $soft, 230, 190)

$mono = New-Object System.Drawing.Font(
  'Consolas', 17, [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
$g.DrawString('# **written** in C++', $mono, $soft, 230, 232)
$g.Dispose()
$bmp.Save((Join-Path $samples 'logo.png'), [System.Drawing.Imaging.ImageFormat]::Png)

# A JPEG copy, used to exercise the JPEG decoder during verification.
$codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() |
  Where-Object { $_.MimeType -eq 'image/jpeg' }
$params = New-Object System.Drawing.Imaging.EncoderParameters 1
$params.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter(
  [System.Drawing.Imaging.Encoder]::Quality, 88)
$build = Join-Path $root 'build'
if (Test-Path $build) {
  $bmp.Save((Join-Path $build 'logo-test.jpg'), $codec, $params)
}
$bmp.Dispose()

Write-Output 'assets written'
