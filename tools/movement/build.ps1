# Builds build\reference.exe (32-bit, like the retail client.dll it loads). -Original: the reconstructed game code, if it is not in this checkout.
param([string]$Original)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$work = "$root\build\movement"
$sdk = if ($Original) { $Original } else { "$root\sdk-decomps-gunman-chronicles" }
New-Item -ItemType Directory -Force "$work\original" | Out-Null
Copy-Item "$root\src\game\shared\gunman\gm_*.*", "$PSScriptRoot\reference.cpp" $work
Copy-Item "$sdk\pm_shared\*", "$sdk\common\*" "$work\original"
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
Push-Location $work
try {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul && cl /nologo /O2 /EHsc /MT /W1 /arch:IA32 /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /Fe..\reference.exe reference.cpp gm_hull.cpp gm_pmhost.cpp original\pm_shared.c original\pm_math.c"
    if ($LASTEXITCODE) { throw 'reference did not compile' }
} finally { Pop-Location }
