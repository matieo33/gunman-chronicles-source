# Builds build\launcher\Gunman.exe, see launcher.cpp. With -Out it is copied into that folder, which has to be the one of the mod.
param([string]$Out, [switch]$NoIcon)   # -NoIcon: for the public download, which holds no game file
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$work = "$root\build\launcher"
New-Item -ItemType Directory -Force $work | Out-Null
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
# The program's name and icon, as Windows shows them. The icon is the original's own and is not in Git.
$icon = @($(if ($Out) { "$Out\original\rewolf.ico" }), "$root\original-retail\rewolf.ico") | Where-Object { -not $NoIcon -and $_ -and (Test-Path $_) } | Select-Object -First 1
$rc = @(
    $(if ($icon) { '1 ICON "' + $icon.Replace('\', '/') + '"' })
    '1 VERSIONINFO FILEVERSION 1,0,0,0 PRODUCTVERSION 1,0,0,0'
    'BEGIN BLOCK "StringFileInfo" BEGIN BLOCK "040904b0" BEGIN'
    'VALUE "FileDescription", "Gunman Chronicles: Source"'
    'VALUE "ProductName", "Gunman Chronicles: Source"'
    'END END BLOCK "VarFileInfo" BEGIN VALUE "Translation", 0x409, 1200 END END')
Set-Content "$work\launcher.rc" $rc
Push-Location $work
try {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul && rc /nologo launcher.rc && cl /nologo /O2 /EHsc /MT /W3 /wd4244 /FeGunman.exe `"$PSScriptRoot\launcher.cpp`" `"$root\src\game\client\gunman\goldsrc\gm_menu.cpp`" user32.lib gdi32.lib advapi32.lib winmm.lib launcher.res"
    if ($LASTEXITCODE) { throw 'the launcher did not compile' }
} finally { Pop-Location }
if ($Out) { Copy-Item "$work\Gunman.exe" $Out -Force }
