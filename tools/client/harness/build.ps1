# Builds build\hudtest.exe, see hudtest.cpp.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$work = "$root\build\hudtest"
$sdk = "$root\sdk-decomps-gunman-chronicles"
New-Item -ItemType Directory -Force "$work\client", "$work\gunman\original", "$work\original\engine", "$work\original\common" | Out-Null
Copy-Item "$root\src\game\shared\gunman\gm_hull.*", "$root\src\game\shared\gunman\gm_link.h", "$root\src\game\shared\gunman\gm_pmhost.*" "$work\gunman"
Copy-Item "$sdk\pm_shared\*", "$sdk\common\*" "$work\gunman\original"
Copy-Item "$root\src\game\server\gunman\goldsrc\*", "$PSScriptRoot\hudtest.cpp" $work
Copy-Item "$sdk\engine\*", "$sdk\common\const.h", "$sdk\common\event_args.h", "$sdk\common\in_buttons.h", "$sdk\common\usercmd.h", "$sdk\common\cvardef.h", "$sdk\common\crc.h" "$work\original\engine"
Copy-Item "$sdk\common\crc.h", "$sdk\common\const.h" "$work\original\common"
Copy-Item "$root\src\game\client\gunman\goldsrc\gm_clientengine.h" "$work\client"
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
Push-Location $work
try {
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul && cl /nologo /O2 /Zi /EHsc /MT /MP /W3 /wd4838 /wd4244 /wd4305 /arch:IA32 /Zc:strictStrings- /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /I. /Fe..\hudtest.exe hudtest.cpp gm_world.cpp gm_physics.cpp gm_services.cpp gm_studio.cpp gm_engine.cpp gm_client.cpp gm_save.cpp gm_linkserver.cpp gunman\gm_hull.cpp gunman\gm_pmhost.cpp gunman\original\pm_math.c /link /SAFESEH:NO /MAP:..\hudtest.map"
    if ($LASTEXITCODE) { throw 'hudtest did not compile' }
} finally { Pop-Location }
