<#
Builds the GunmanModel shader of src/materialsystem/gunman into bin\game_shader_dx9.dll and shaders\fxc\*.vcs.

  pwsh -File build_shaders.ps1 [-Out C:\Dev\gunman_test] [-Sdk C:\Dev\source-sdk-2013-sp]

-Out is the mod folder. -Sdk is only read; Valve's files in it are used as they are. Needs the Visual Studio C++ tools, the
Windows SDK (for Microsoft's shader compiler fxc.exe) and Python. Why it is built this way: MODEL_PORTING.md.
#>
param([string]$Out, [string]$Sdk = 'C:\Dev\source-sdk-2013-sp')
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$src, $work, $shader = "$Sdk\src", "$repo\build\shader", "$repo\src\materialsystem\gunman"
if (-not $Out) { $Out = "$work\mod" }
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'No Visual Studio C++ tools found' }
$fxc = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x86\fxc.exe" | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
if (-not $fxc) { throw 'No fxc.exe found; install the Windows SDK' }
New-Item -ItemType Directory -Force $work, "$Out\bin", "$Out\shaders\fxc" | Out-Null

python -I "$PSScriptRoot\compile_shaders.py" $fxc.FullName "$src\materialsystem\stdshaders" $work "$Out\shaders\fxc" "$shader\gunman_model_vs20.fxc" "$shader\gunman_model_ps20b.fxc"
if ($LASTEXITCODE) { throw 'the shaders did not compile' }

$defines = 'NDEBUG', 'RAD_TELEMETRY_DISABLED', 'WIN32', '_WIN32', 'COMPILER_MSVC32', 'COMPILER_MSVC', '_CRT_SECURE_NO_DEPRECATE',
    '_CRT_NONSTDC_NO_DEPRECATE', '_ALLOW_RUNTIME_LIBRARY_MISMATCH', '_ALLOW_ITERATOR_DEBUG_LEVEL_MISMATCH', '_ALLOW_MSC_VER_MISMATCH',
    'MEMOVERRIDE_MODULE=game_shader_dx9', 'DLLNAME=game_shader_dx9', 'STDSHADER_DX9_DLL_EXPORT', 'FAST_MATERIALVAR_ACCESS',
    'GAME_SHADER_DLL', 'USE_ACTUAL_DX'
$options = '/nologo /LD /O2 /EHsc /MT /W0 /Zc:strictStrings- /Zc:threadSafeInit- /Zc:sizedDealloc- /Zc:forScope /TP /permissive ' +
    (($defines | ForEach-Object { "/D$_" }) -join ' ') + " /I`"$repo\tools\sdk_spike\compat`" /I." +
    ((@('common', 'public', 'public\tier0', 'public\tier1') | ForEach-Object { " /I`"$src\$_`"" }) -join '')
$link = "/link /SAFESEH:NO /LIBPATH:`"$src\lib\public`" shaderlib.lib mathlib.lib tier0.lib tier1.lib tier2.lib vstdlib.lib " +
    'legacy_stdio_definitions.lib user32.lib advapi32.lib version.lib winmm.lib'
$compile = "@cl $options /Fegame_shader_dx9.dll `"$shader\gunman_model.cpp`" $link"
Set-Content "$work\build.cmd" "@call `"$vs\VC\Auxiliary\Build\vcvarsall.bat`" x64_x86 >nul`r`n$compile"
Push-Location $work
try {
    cmd /c .\build.cmd
    if ($LASTEXITCODE) { throw 'the shader DLL did not compile' }
} finally { Pop-Location }
Copy-Item "$work\game_shader_dx9.dll" "$Out\bin" -Force
"written: $Out\bin\game_shader_dx9.dll, $Out\shaders\fxc\gunman_model_*.vcs"
