# Builds build\pose_check.exe from Valve's own bone_setup.cpp, and build\pose_check_game.exe from the file as it is in the SDK
# folder, which tools/build/build_game.ps1 changes for the game. Used by check_models.py.
param([string]$Sdk = 'C:\Dev\source-sdk-2013-sp\src')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
$defines = 'NDEBUG', 'RAD_TELEMETRY_DISABLED', 'WIN32', '_WIN32', 'COMPILER_MSVC32', 'COMPILER_MSVC', '_CRT_SECURE_NO_DEPRECATE',
    '_CRT_NONSTDC_NO_DEPRECATE', '_ALLOW_RUNTIME_LIBRARY_MISMATCH', '_ALLOW_ITERATOR_DEBUG_LEVEL_MISMATCH', '_ALLOW_MSC_VER_MISMATCH',
    'MEMOVERRIDE_MODULE=pose_check'
$options = '/nologo /O2 /EHsc /MT /W0 /MP /Zc:strictStrings- /Zc:threadSafeInit- /Zc:sizedDealloc- /Zc:forScope /TP /permissive ' +
    (($defines | ForEach-Object { "/D$_" }) -join ' ') + " /I`"$root\tools\sdk_spike\compat`"" +
    ((@('common', 'public', 'public\tier0', 'public\tier1') | ForEach-Object { " /I`"$Sdk\$_`"" }) -join '')
$sources = "`"$PSScriptRoot\pose_check.cpp`" " + ((@('studio', 'collisionutils') | ForEach-Object { "`"$Sdk\public\$_.cpp`"" }) -join ' ')
$link = "/link /SAFESEH:NO /LIBPATH:`"$Sdk\lib\public`" tier0.lib tier1.lib tier2.lib vstdlib.lib mathlib.lib legacy_stdio_definitions.lib user32.lib"
foreach ($name in 'pose_check', 'pose_check_game') {
    $work = "$root\build\$name"
    New-Item -ItemType Directory -Force $work | Out-Null
    if ($name -eq 'pose_check') {
        cmd /c "git -C `"$Sdk`" show HEAD:./public/bone_setup.cpp > `"$work\bone_setup.cpp`""
        if ($LASTEXITCODE) { throw 'cannot read the original bone_setup.cpp' }
    } else { Copy-Item "$Sdk\public\bone_setup.cpp" $work -Force }
    Set-Content "$work\build.cmd" "@call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul`r`n@cl $options /Fe..\$name.exe bone_setup.cpp $sources $link"
    Push-Location $work
    try {
        cmd /c .\build.cmd
        if ($LASTEXITCODE) { throw "$name did not compile" }
    } finally { Pop-Location }
}
