# Puts the game folder into Steam's library and draws the pictures for its page there.
#   pwsh -File tools/build/steam.ps1 [-Mod C:\Dev\gunman_test] [-Original original-retail]
# A link in steamapps\sourcemods points to the game folder, so there is one game with one set of saves. Steam has to be
# restarted before it shows it. The pictures go into <Mod>\steam, made from the original's menu picture; they are game files and
# never belong in Git. Steam takes them by hand (right click, "Manage" or "Set custom artwork").
param([string]$Mod = 'C:\Dev\gunman_test', [string]$Original = "$PSScriptRoot\..\..\original-retail")
$ErrorActionPreference = 'Stop'
if (-not (Test-Path "$Mod\gameinfo.txt")) { throw "$Mod is not the folder of the game" }

$steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamPath.Replace('/', '\')
$link = "$steam\steamapps\sourcemods\gunman_chronicles_source"
if ((Resolve-Path $Mod).Path -eq $link) {                                   # installed right there: nothing to link
} elseif (Test-Path $link) {
    $target = (Get-Item $link).Target
    if ($target -ne (Resolve-Path $Mod).Path) { throw "$link is there already and leads to '$target'" }
} else {
    New-Item -ItemType Junction -Path $link -Target (Resolve-Path $Mod).Path | Out-Null
}
"linked: $link"

Add-Type -AssemblyName System.Drawing
$picture = [System.Drawing.Image]::FromFile((Resolve-Path "$Original\rewolf\gfx\shell\splash.bmp").Path)     # 640 x 480
New-Item -ItemType Directory -Force "$Mod\steam" | Out-Null

# A part of the picture (x, y, width, height), stretched to the size Steam wants
function Save-Part($name, $wide, $tall, $x, $y, $w, $h) {
    $target = New-Object System.Drawing.Bitmap $wide, $tall
    $g = [System.Drawing.Graphics]::FromImage($target)
    $g.InterpolationMode = 'HighQualityBicubic'
    $g.PixelOffsetMode = 'HighQuality'
    $g.DrawImage($picture, (New-Object System.Drawing.Rectangle 0, 0, $wide, $tall), $x, $y, $w, $h, 'Pixel')
    $g.Dispose()
    $target.Save("$Mod\steam\$name.png", 'Png')
    $target.Dispose()
}
Save-Part 'cover' 600 900 144 0 332 480          # the upright picture in the library; the name at the top stays whole
Save-Part 'header' 920 430 0 0 640 299           # the wide one
Save-Part 'background' 1920 620 0 60 640 207     # behind the game's page, without the name: Steam writes its own there
$picture.Dispose()
"pictures: $Mod\steam"
