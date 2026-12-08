<#
.SYNOPSIS
Draws the Steam library pictures for adding Core of Light to Steam as a non-Steam game (#202): capsule.png
(600x900), wide.png (920x430), hero.png (3840x1240), logo.png (transparent) and icon.png (256x256), with a
README.txt that credits the artwork, zipped as CoreOfLight-Steam-Art.zip into -OutDir. Only the start
screen's look: morpheus284's sky and icon (CC BY 4.0, assets/ui/morpheus284) and the name in Noto Sans from
fonts/; no art from the discs.

.USAGE
    tools/make_steam_art.ps1 [-OutDir <folder>]   (default installer\Output)
#>
param([string]$OutDir = "")

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "drawing.ps1")
if (-not $OutDir) { $OutDir = Join-Path $PSScriptRoot "..\installer\Output" }
$art = Join-Path $PSScriptRoot "..\assets\ui\morpheus284"
$sky = [System.Drawing.Image]::FromFile((Resolve-Path (Join-Path $art "background.jpg")).Path)
$icon = [System.Drawing.Image]::FromFile((Resolve-Path (Join-Path $art "icon.png")).Path)
$folder = Join-Path (New-Item -ItemType Directory -Force $OutDir).FullName "CoreOfLight-Steam-Art"
New-Item -ItemType Directory -Force $folder | Out-Null

# The sky over the whole picture, its top left corner (the floating islands) at -ShiftX.
function Add-Sky($g, [int]$w, [int]$h, [double]$shiftX = 0) {
    $scale = [math]::Max(($w - $shiftX) / $sky.Width, $h / $sky.Height)
    $g.DrawImage($sky, [single]$shiftX, [single]0, [single]($sky.Width * $scale), [single]($sky.Height * $scale))
}

# Darker towards the bottom, so the name reads on the light clouds.
function Add-Shade($g, [int]$w, [int]$h, [double]$from) {
    $brush = New-Object System.Drawing.Drawing2D.LinearGradientBrush (Get-Point 0 $from), (Get-Point 0 ($h + 1)), (Get-Color 0 6 16 50), (Get-Color 150 6 16 50)
    $g.FillRectangle($brush, [single]0, [single]$from, [single]$w, [single]($h - $from))
}

# The icon with a warm glow behind it, centred on (cx, cy).
# -Glow: the glow's radius as a part of the size (the logo's stays inside its transparent canvas).
function Add-Icon($g, [double]$cx, [double]$cy, [double]$size, [double]$glow = 0.85) {
    Add-Glow $g $cx $cy ($size * $glow) (Get-Color 90 255 210 100) (Get-Color 0 255 210 100)
    $g.DrawImage($icon, [single]($cx - $size / 2), [single]($cy - $size / 2), [single]$size, [single]$size)
}

# The name as on the README banner: gold, a dark brown outline and a soft shadow.
function Add-Title($g, [string]$text, [double]$x, [double]$y, [double]$size) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddString($text, $bold, 0, [single]$size, (Get-Point $x $y), [System.Drawing.StringFormat]::GenericTypographic)
    $shadow = $path.Clone()
    $move = New-Object System.Drawing.Drawing2D.Matrix
    $move.Translate([single]($size * 0.03), [single]($size * 0.06))
    $shadow.Transform($move)
    $g.FillPath((New-Object System.Drawing.SolidBrush (Get-Color 110 6 16 50)), $shadow)
    $pen = New-Object System.Drawing.Pen (Get-Color 255 92 50 10), ([single]($size * 0.12))
    $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    $g.DrawPath($pen, $path)
    $box = $path.GetBounds()
    $fill = New-Object System.Drawing.Drawing2D.LinearGradientBrush (Get-Point 0 $box.Top), (Get-Point 0 ($box.Bottom + 1)), (Get-Color 255 255 228 116), (Get-Color 255 250 176 36)
    $g.FillPath($fill, $path)
}

# The largest size up to $max at which $text fits into $width.
function Get-FitSize($g, [string]$text, [double]$max, [double]$width) {
    $w = Get-TextWidth $g $text $max $bold
    if ($w -le $width) { return $max }
    return [math]::Floor($max * $width / $w)
}

$name = "Core of Light"
$kicker = "SKYLANDERS"

# --- The library capsule, 600x900 ----------------------------------------------------------------
$bmp, $g = New-Canvas 600 900
Add-Sky $g 600 900 -120
Add-Shade $g 600 900 420
Add-Icon $g 300 360 298
$kw = Get-TextWidth $g $kicker 34 $bold
Add-Text $g $kicker (300 - ($kw + 9 * 8) / 2) 590 34 $bold $gold 8
$size = Get-FitSize $g $name 96 520
Add-Title $g $name (300 - (Get-TextWidth $g $name $size $bold) / 2) 640 $size
$g.Dispose()
Save-Png $bmp $folder "capsule.png"

# --- The wide capsule, 920x430 -------------------------------------------------------------------
$bmp, $g = New-Canvas 920 430
Add-Sky $g 920 430 -160
Add-Shade $g 920 430 200
Add-Icon $g 200 215 260
Add-Text $g $kicker 362 120 28 $bold $gold 6
$size = Get-FitSize $g $name 92 520
Add-Title $g $name 356 160 $size
$g.Dispose()
Save-Png $bmp $folder "wide.png"

# --- The hero, 3840x1240: the sky alone (Steam puts the logo over it) ----------------------------
$bmp, $g = New-Canvas 3840 1240
Add-Sky $g 3840 1240
$g.Dispose()
Save-Png $bmp $folder "hero.png"

# --- The logo, transparent: icon and name side by side --------------------------------------------
$probe, $pg = New-Canvas 1 1
$titleSize = 150
$logoW = [int](40 + 300 + 50 + (Get-TextWidth $pg $name $titleSize $bold) + 60)
$pg.Dispose(); $probe.Dispose()
$bmp, $g = New-Canvas $logoW 380
Add-Icon $g 190 190 300 0.62
Add-Text $g $kicker 396 70 44 $bold $gold 10
Add-Title $g $name 390 128 $titleSize
$g.Dispose()
Save-Png $bmp $folder "logo.png"

# --- The icon, 256x256 -----------------------------------------------------------------------------
$bmp, $g = New-Canvas 256 256
$g.DrawImage($icon, [single]0, [single]0, [single]256, [single]256)
$g.Dispose()
Save-Png $bmp $folder "icon.png"

$sky.Dispose(); $icon.Dispose()

$readme = @"
Core of Light - Steam library pictures

For adding Core of Light to Steam as a non-Steam game:

- capsule.png (600x900): Library, right-click Core of Light > Manage > Set custom artwork.
- hero.png (3840x1240) and logo.png: on its page, right-click the big picture at the top
  for Set custom background and Set custom logo.
- wide.png (920x430) and icon.png (256x256): for tools such as Steam ROM Manager or
  SteamGridDB, which set the rest.

The sky and the icon are morpheus284's artwork (https://github.com/morpheus284) from the
launcher's start screen, under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).
The name is set in Noto Sans (SIL Open Font License). No art from the games.
"@
[IO.File]::WriteAllText((Join-Path $folder "README.txt"), ($readme -replace "`r?`n", "`r`n"), (New-Object System.Text.UTF8Encoding $false))

$zip = Join-Path (Split-Path $folder) "CoreOfLight-Steam-Art.zip"
Remove-Item $zip -ErrorAction SilentlyContinue
Compress-Archive -Path (Join-Path $folder "*") -DestinationPath $zip
Write-Output "wrote $zip"
