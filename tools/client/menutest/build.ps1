# Builds build\menutest.exe, see menutest.cpp.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$work = "$root\build\menutest"
New-Item -ItemType Directory -Force $work | Out-Null
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
Push-Location $work
try {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul && cl /nologo /O2 /Zi /EHsc /MT /W3 /wd4244 /Fe..\menutest.exe `"$PSScriptRoot\menutest.cpp`" `"$root\src\game\client\gunman\goldsrc\gm_menu.cpp`" user32.lib gdi32.lib"
    if ($LASTEXITCODE) { throw 'menutest did not compile' }
} finally { Pop-Location }
