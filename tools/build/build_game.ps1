<#
Builds the Gunman game DLLs: the SDK of build_sdk.ps1 (run that first) plus src/ and the changes listed below.

  pwsh -File build_game.ps1 [-Sdk C:\Dev\source-sdk-2013-sp] [-Out C:\Dev\gunman_test\bin] [-Jobs 12]

Gunman's movement code is compiled from sdk-decomps-gunman-chronicles as it is; this repository holds no copy of it.
#>
param([string]$Sdk = 'C:\Dev\source-sdk-2013-sp', [string]$Out, [int]$Jobs = 12)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$src = "$Sdk\src"

# Only write what changed, so the compiler only rebuilds that.
function Copy-Changed($From, $To) {
    if ((Test-Path $To) -and (Get-FileHash $From).Hash -eq (Get-FileHash $To).Hash) { return }
    New-Item -ItemType Directory -Force (Split-Path $To) | Out-Null
    Copy-Item $From $To -Force
    (Get-Item $To).LastWriteTime = Get-Date
}
Get-ChildItem "$repo\src" -Recurse -File | ForEach-Object { Copy-Changed $_.FullName "$src$($_.FullName.Substring("$repo\src".Length))" }
$original = "$repo\sdk-decomps-gunman-chronicles"
foreach ($f in 'pm_shared\pm_shared.c', 'pm_shared\pm_math.c', 'pm_shared\pm_shared.h', 'pm_shared\pm_defs.h', 'pm_shared\pm_info.h', 'pm_shared\pm_movevars.h',
    'pm_shared\pm_debug.h', 'pm_shared\pm_materials.h', 'common\mathlib.h', 'common\const.h', 'common\usercmd.h', 'common\pmtrace.h') {
    Copy-Changed "$original\$f" "$src\game\shared\gunman\original\$(Split-Path $f -Leaf)"
}

# Changes to Valve's files: file, old text, new text. Every one is a value or a hook from the original game.
$t = "`t"
$changes = @(
    # movement: use ours
    , @('game\shared\hl2\hl_gamemovement.cpp', "#ifndef PORTAL$t// Portal inherits", "#if 0 // Gunman exposes gm_gamemovement.cpp instead$t// Portal inherits")
    , @('game\server\player.h', "friend class CHL2GameMovement;", "friend class CHL2GameMovement; friend class CGunmanGameMovement;")
    , @('game\client\c_baseplayer.h', "friend class CHL2GameMovement;", "friend class CHL2GameMovement; friend class CGunmanGameMovement;")
    # engine defaults, read from the running original
    , @('game\shared\movevars_shared.cpp', "DEFAULT_GRAVITY_STRING$t`"600`"", "DEFAULT_GRAVITY_STRING$t`"800`"")
    , @('game\shared\movevars_shared.cpp', '"sv_bounce","0"', '"sv_bounce","1"')
    , @('game\shared\movevars_shared.cpp', '"sv_maxvelocity","3500"', '"sv_maxvelocity","2000"')
    , @('game\shared\movevars_shared.cpp', '"sv_rollangle", "0"', '"sv_rollangle", "2"')
    # dlls/player.h
    , @('game\shared\shareddefs.h', '922.5f //', '1024.0f //')
    , @('game\shared\shareddefs.h', '526.5f //', '580.0f //')
    , @('game\shared\shareddefs.h', "FLOATING_OBJECT${t}173 //", "FLOATING_OBJECT${t}200 //")
    , @('game\shared\shareddefs.h', "MIN_BOUNCE_SPEED$t${t}173", "MIN_BOUNCE_SPEED$t${t}200")
    , @('game\shared\shareddefs.h', '303.0f //', '350.0f //')
    # eye heights above the feet: 12 above the centre of a crouched player, 8 below that of a dead one
    , @('game\shared\gamerules.cpp', "Vector( 0, 0, 28 ),$t$t$t//VEC_DUCK_VIEW", "Vector( 0, 0, 30 ),$t$t$t//VEC_DUCK_VIEW")
    , @('game\shared\gamerules.cpp', "Vector( 0, 0, 14 )$t$t$t//VEC_DEAD", "Vector( 0, 0, 28 )$t$t$t//VEC_DEAD")
    # cl_dll/input.cpp: the speed key walks at 0.3
    , @('game\client\in_main.cpp', "$t// float spd;", "${t}static ConVar cl_movespeedkey( `"cl_movespeedkey`", `"0.3`" );`n${t}if ( in_speed.state & 1 ) { cmd->forwardmove *= cl_movespeedkey.GetFloat(); cmd->sidemove *= cl_movespeedkey.GetFloat(); cmd->upmove *= cl_movespeedkey.GetFloat(); }")
    # cl_dll/view.cpp: head bob and stairs
    , @('game\shared\baseplayer_shared.cpp', "$t${t}SmoothViewOnStairs( eyeOrigin );", "#ifdef CLIENT_DLL`n$t${t}extern void GM_CalcView( C_BasePlayer *, Vector & );`n$t${t}GM_CalcView( this, eyeOrigin );`n#endif")
    , @('game\shared\hl2\basehlcombatweapon_shared.cpp', '"cl_bob","0.002"', '"cl_bob","0.01"')
    # no physics body for the player: it would push him out of places that are open in the original
    , @('game\server\props.cpp', '"sv_turbophysics", "0"', '"sv_turbophysics", "1"')
    , @('game\shared\obstacle_pushaway.cpp', '"sv_turbophysics", "0"', '"sv_turbophysics", "1"')
)
foreach ($c in $changes) {
    $f = "$src\$($c[0])"
    $enc = [Text.Encoding]::Latin1
    $text = [IO.File]::ReadAllText($f, $enc)
    # done already: the new text is there and the old text is gone (or is part of the new)
    if ($text.Contains($c[2]) -and (-not $text.Contains($c[1]) -or $c[2].Contains($c[1]))) { continue }
    if (-not $text.Contains($c[1])) { throw "$($c[0]) does not contain: $($c[1])" }
    [IO.File]::WriteAllText($f, $text.Replace($c[1], $c[2]), $enc)
}

# x87 math, like the original; the SDK compiles everything as C++ unless told otherwise
$plain = "`n$t$t$t{`n$t$t$t$t`$Configuration`n$t$t$t$t{`n$t$t$t$t$t`$Compiler`n$t$t$t$t$t{`n$t$t$t$t$t$t`$Create/UsePrecompiledHeader $t`"Not Using Precompiled Headers`"`n$t$t$t$t$t$t`$AdditionalOptions $t`"/arch:IA32`"`n$t$t$t$t$t}`n$t$t$t$t}`n$t$t$t}"
$shared = 'gm_gamemovement.cpp', 'gm_hull.cpp', 'gm_pmhost.cpp', 'original\pm_shared.c', 'original\pm_math.c' | ForEach-Object {
    "$t$t$t`$File$t`"`$SRCDIR\game\shared\gunman\$_`"$(if ($_ -like '*.c') { $plain.Replace('/arch:IA32', '/arch:IA32 /TC') } elseif ($_ -ne 'gm_gamemovement.cpp') { $plain })"
}
$own = @{ server = 'gm_func_ladder.cpp', 'gm_movetest.cpp'; client = , 'gm_view.cpp' }
$regenerate = $false
foreach ($side in 'server', 'client') {
    $f = "$src\game\$side\${side}_hl2.vpc"
    $text = [IO.File]::ReadAllText($f)
    $clean = [regex]::Replace($text, '(?s)\r?\n[^\n]*// Gunman begin.*?// Gunman end', '')
    $list = ($shared + ($own[$side] | ForEach-Object { "$t$t$t`$File$t`"gunman\$_`"" })) -join "`n"
    $line = "`"`$SRCDIR\game\shared\hl2\hl_gamemovement.h`""
    if (-not $clean.Contains($line)) { throw "$f does not look as expected" }
    $new = $clean.Replace($line, "$line`n$t$t$t// Gunman begin`n$list`n$t$t$t// Gunman end")
    if ($new -ne $text) { [IO.File]::WriteAllText($f, $new); $regenerate = $true }
}
if ($regenerate) {
    Push-Location $src
    try { .\devtools\bin\vpc.exe /hl2 +game /mksln games.sln /2013 | Out-Null } finally { Pop-Location }
    foreach ($p in 'client\client_hl2', 'server\server_hl2') {
        $f = "$src\game\$p.vcxproj"
        [IO.File]::WriteAllText($f, [IO.File]::ReadAllText($f).Replace('$(VCInstallDir)bin\ml.exe', '$(VCToolsInstallDir)bin\Hostx64\x86\ml.exe'))
    }
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -find MSBuild\Current\Bin\MSBuild.exe | Select-Object -First 1
if (-not $msbuild) { throw 'No Visual Studio C++ tools found' }
$env:_CL_ = "/WX- /Zc:strictStrings- /Zc:threadSafeInit- /Zc:sizedDealloc- /MP$Jobs /I`"$repo\tools\sdk_spike\compat`""
$logs = New-Item -ItemType Directory -Force "$Sdk\build_logs"
foreach ($side in 'server', 'client') {
    $env:_LINK_ = 'legacy_stdio_definitions.lib /SAFESEH:NO /WX:NO'
    if ($side -eq 'client') { $env:_LINK_ += ' /FORCE:MULTIPLE' }        # see build_sdk.ps1
    $log = "$logs\gunman_$side.log"
    & $msbuild "$src\game\$side\${side}_hl2.vcxproj" /p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v145 /p:WindowsTargetPlatformVersion=10.0 /p:PreferredToolArchitecture=x64 /nologo /v:m *> $log
    if ($LASTEXITCODE) { Select-String $log -Pattern 'error [A-Z]+\d+' | ForEach-Object Line | Sort-Object -Unique | Select-Object -First 25; throw "$side failed, see $log" }
    $bad = Select-String $log -Pattern 'LNK(4006|2001|2019)' | Where-Object Line -notmatch '_hypot'
    if ($bad) { throw "Unexpected linker conflict: $($bad[0].Line)" }
    "built $side"
    if ($Out) { Copy-Item "$Sdk\game\mod_hl2\bin\$side.dll" $Out -Force }
}
