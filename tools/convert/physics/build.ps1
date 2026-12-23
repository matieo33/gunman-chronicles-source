# Builds build\physbuild.exe (32-bit, like vphysics.dll).
$ErrorActionPreference = 'Stop'
$root = Resolve-Path "$PSScriptRoot\..\..\.."
$out = New-Item -ItemType Directory -Force "$root\build"
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul && cl /nologo /O2 /EHsc /MT /W3 /D_CRT_SECURE_NO_WARNINGS /Fe`"$out\physbuild.exe`" /Fo`"$out\physbuild.obj`" `"$PSScriptRoot\physbuild.cpp`""
if ($LASTEXITCODE) { throw 'physbuild did not compile' }
