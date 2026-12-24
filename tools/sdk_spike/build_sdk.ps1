<#
Builds Valve's unmodified Source SDK 2013 "singleplayer" mod_hl2 DLLs with Visual Studio 2026 (v145).

  pwsh -File build_sdk.ps1 [-Sdk C:\Dev\source-sdk-2013-sp] [-Jobs 12]

Clones the pinned commit if the folder is missing. Two source files change, both for the newer compiler:
  Panel.h          one inherited base class made public (no layout change)
  memoverride.cpp  taken from Valve's own master branch, which supports the newer C runtime
#>
param([string]$Sdk = 'C:\Dev\source-sdk-2013-sp', [int]$Jobs = 12)
$ErrorActionPreference = 'Stop'
$spCommit = '77567eb4bce8d7b6b7f73e929fcde3a331c0216e'
$masterCommit = '20709ee115380dea9bdab5da70243262d25ae1dd'
$url = 'https://github.com/ValveSoftware/source-sdk-2013'

if (-not (Test-Path "$Sdk\src")) {          # the commit itself, not the branch: that may have moved on
    git init --quiet $Sdk
    git -C $Sdk fetch --quiet --depth 1 "$url.git" $spCommit
    git -C $Sdk checkout --quiet FETCH_HEAD
}
$head = git -C $Sdk rev-parse HEAD
if ($head -ne $spCommit) { throw "Expected SDK commit $spCommit, found $head" }
$src = "$Sdk\src"

$panel = "$src\public\vgui_controls\Panel.h"
$text = [IO.File]::ReadAllText($panel)
$text = $text.Replace('public IClientPanel, virtual IForceVirtualInheritancePanel', 'public IClientPanel, public virtual IForceVirtualInheritancePanel')
if (-not $text.Contains('public virtual IForceVirtualInheritancePanel')) { throw 'Panel.h does not look as expected' }
[IO.File]::WriteAllText($panel, $text)
Invoke-WebRequest "$($url.Replace('github.com','raw.githubusercontent.com'))/$masterCommit/src/public/tier0/memoverride.cpp" -OutFile "$src\public\tier0\memoverride.cpp"

# VPC reports a missing registry key for the .sln; the project files are complete before that point.
Push-Location $src
try { .\devtools\bin\vpc.exe /hl2 +game /mksln games.sln /2013 | Out-Null } finally { Pop-Location }
foreach ($p in 'client\client_hl2', 'server\server_hl2') {
    $f = "$src\game\$p.vcxproj"
    [IO.File]::WriteAllText($f, [IO.File]::ReadAllText($f).Replace('$(VCInstallDir)bin\ml.exe', '$(VCToolsInstallDir)bin\Hostx64\x86\ml.exe'))
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -find MSBuild\Current\Bin\MSBuild.exe | Select-Object -First 1
if (-not $msbuild) { throw 'No Visual Studio C++ tools found' }

# Compatibility switches stay outside Valve's project files. INCLUDE paths with spaces need the quotes.
$env:_CL_ = "/WX- /Zc:strictStrings- /Zc:threadSafeInit- /Zc:sizedDealloc- /MP$Jobs /I`"$PSScriptRoot\compat`""
$logs = New-Item -ItemType Directory -Force "$Sdk\build_logs"
foreach ($p in 'tier1\tier1', 'mathlib\mathlib', 'raytrace\raytrace', 'vgui2\vgui_controls\vgui_controls', 'game\server\server_hl2', 'game\client\client_hl2') {
    $env:_LINK_ = 'legacy_stdio_definitions.lib /SAFESEH:NO /WX:NO'
    # Valve's prebuilt particles.lib carries its own copy of hypot().
    if ($p -like '*client*') { $env:_LINK_ += ' /FORCE:MULTIPLE' }
    $log = "$logs\$(Split-Path $p -Leaf).log"
    & $msbuild "$src\$p.vcxproj" /p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v145 /p:WindowsTargetPlatformVersion=10.0 /p:PreferredToolArchitecture=x64 /nologo /v:m *> $log
    if ($LASTEXITCODE) { throw "$p failed, see $log" }
    "built $p"
}
$bad = Select-String "$logs\client_hl2.log" -Pattern 'LNK(4006|2001|2019)' | Where-Object Line -notmatch '_hypot'
if ($bad) { throw "Unexpected linker conflict: $($bad[0].Line)" }
Get-ChildItem "$Sdk\game\mod_hl2\bin\*.dll" | Select-Object Name, Length
