# Generates the branded wizard artwork used by installer/Markdown-Author.iss.
# Run this again after changing the artwork:  scripts\make-installer-assets.ps1
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $PSScriptRoot
$outDir = Join-Path $root 'installer'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

function New-RoundedPath([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
  $path = New-Object System.Drawing.Drawing2D.GraphicsPath
  $d = $r * 2
  $path.AddArc($x, $y, $d, $d, 180, 90)
  $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
  $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
  $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
  $path.CloseFigure()
  return $path
}

# ---- large wizard image (shown on the Welcome and Finished pages) ----------
# Drawn at 2x the 240x459 design size so it stays crisp on high-DPI displays.
$w = 480
$h = 918
$large = New-Object System.Drawing.Bitmap $w, $h,
  ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($large)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$g.InterpolationMode = 'HighQualityBicubic'

$rect = New-Object System.Drawing.Rectangle 0, 0, $w, $h
$bg = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
  $rect,
  [System.Drawing.Color]::FromArgb(255, 15, 18, 32),
  [System.Drawing.Color]::FromArgb(255, 88, 74, 214),
  62)
$g.FillRectangle($bg, $rect)

$badgeX = 136
$badgeY = 224
$badgeS = 208
$shadowPath = New-RoundedPath $badgeX ($badgeY + 12) $badgeS $badgeS 44
$shadow = New-Object System.Drawing.SolidBrush(
  [System.Drawing.Color]::FromArgb(60, 0, 0, 0))
$g.FillPath($shadow, $shadowPath)
$shadow.Dispose()
$shadowPath.Dispose()

$badgeRect = New-Object System.Drawing.Rectangle $badgeX, $badgeY, $badgeS, $badgeS
$badgePath = New-RoundedPath $badgeX $badgeY $badgeS $badgeS 44
$badgeBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
  $badgeRect,
  [System.Drawing.Color]::White,
  [System.Drawing.Color]::FromArgb(255, 213, 225, 255),
  70)
$g.FillPath($badgeBrush, $badgePath)
$badgeBrush.Dispose()
$badgePath.Dispose()

$sf = New-Object System.Drawing.StringFormat
$sf.Alignment = 'Center'
$sf.LineAlignment = 'Center'

$markFont = New-Object System.Drawing.Font(
  'Segoe UI', 112, [System.Drawing.FontStyle]::Bold,
  [System.Drawing.GraphicsUnit]::Pixel)
$markBrush = New-Object System.Drawing.SolidBrush(
  [System.Drawing.Color]::FromArgb(255, 47, 66, 190))
$g.DrawString('M', $markFont, $markBrush,
  (New-Object System.Drawing.RectangleF $badgeX, ($badgeY - 8), $badgeS, $badgeS), $sf)
$markFont.Dispose()
$markBrush.Dispose()

$white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
$titleFont = New-Object System.Drawing.Font(
  'Segoe UI', 38, [System.Drawing.FontStyle]::Bold,
  [System.Drawing.GraphicsUnit]::Pixel)
$g.DrawString('Markdown Author', $titleFont, $white,
  (New-Object System.Drawing.RectangleF 20, 468, 440, 60), $sf)
$titleFont.Dispose()

$soft = New-Object System.Drawing.SolidBrush(
  [System.Drawing.Color]::FromArgb(230, 199, 211, 255))
$subFont = New-Object System.Drawing.Font(
  'Segoe UI', 21, [System.Drawing.FontStyle]::Regular,
  [System.Drawing.GraphicsUnit]::Pixel)
$g.DrawString('Native Markdown editor', $subFont, $soft,
  (New-Object System.Drawing.RectangleF 20, 538, 440, 40), $sf)
$subFont.Dispose()

$linePen = New-Object System.Drawing.Pen(
  [System.Drawing.Color]::FromArgb(80, 255, 255, 255), 2)
$g.DrawLine($linePen, 210, 610, 270, 610)
$linePen.Dispose()

$capFont = New-Object System.Drawing.Font(
  'Segoe UI', 16, [System.Drawing.FontStyle]::Regular,
  [System.Drawing.GraphicsUnit]::Pixel)
$capBrush = New-Object System.Drawing.SolidBrush(
  [System.Drawing.Color]::FromArgb(175, 188, 199, 238))
$g.DrawString('WINDOWS x64', $capFont, $capBrush,
  (New-Object System.Drawing.RectangleF 20, 830, 440, 30), $sf)
$capFont.Dispose()
$capBrush.Dispose()
$soft.Dispose()
$white.Dispose()
$sf.Dispose()
$g.Dispose()
$large.Save((Join-Path $outDir 'wizard-large.png'),
  [System.Drawing.Imaging.ImageFormat]::Png)
$large.Dispose()

# ---- small wizard image (upper-right corner, transparent background) ------
$s = 294
$small = New-Object System.Drawing.Bitmap $s, $s,
  ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($small)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$g.Clear([System.Drawing.Color]::Transparent)

$inset = 12.0
$size = $s - $inset * 2
$tileRect = New-Object System.Drawing.Rectangle $inset, $inset, $size, $size
$tile = New-RoundedPath $inset $inset $size $size 58
$tileBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
  $tileRect,
  [System.Drawing.Color]::FromArgb(255, 30, 41, 84),
  [System.Drawing.Color]::FromArgb(255, 88, 74, 214),
  60)
$g.FillPath($tileBrush, $tile)
$tileBrush.Dispose()
$rim = New-Object System.Drawing.Pen(
  [System.Drawing.Color]::FromArgb(40, 255, 255, 255), 3)
$g.DrawPath($rim, $tile)
$rim.Dispose()
$tile.Dispose()

$sf = New-Object System.Drawing.StringFormat
$sf.Alignment = 'Center'
$sf.LineAlignment = 'Center'
$markFont = New-Object System.Drawing.Font(
  'Segoe UI', 160, [System.Drawing.FontStyle]::Bold,
  [System.Drawing.GraphicsUnit]::Pixel)
$white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::White)
$g.DrawString('M', $markFont, $white,
  (New-Object System.Drawing.RectangleF 0, -6, $s, $s), $sf)
$markFont.Dispose()
$white.Dispose()
$sf.Dispose()
$g.Dispose()
$small.Save((Join-Path $outDir 'wizard-small.png'),
  [System.Drawing.Imaging.ImageFormat]::Png)
$small.Dispose()

Write-Output 'installer artwork written'
