<#
Checks that saves and level transitions work in the built SDK. Opens a game window for about 40 seconds.

  pwsh -File test_save_transition.ps1 [-Sdk C:\Dev\source-sdk-2013-sp] [-Base <Source SDK Base 2013 Singleplayer>]

Steam must be running, with the SDK Base on its "upcoming" beta branch.
#>
param([string]$Sdk = 'C:\Dev\source-sdk-2013-sp',
      [string]$Base = 'C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Singleplayer')
$ErrorActionPreference = 'Stop'
$mod = "$Sdk\game\mod_hl2"; $log = "$mod\console.log"
if (Get-Process hl2 -ErrorAction SilentlyContinue) { throw 'Close the running Source game first' }

$vmf = "$Sdk\test_maps"
python -I "$PSScriptRoot\make_test_maps.py" $vmf | Out-Null
foreach ($m in 'm1_a', 'm1_b') {
    foreach ($t in 'vbsp', 'vvis', 'vrad') { & "$Base\bin\$t.exe" -game $mod "$vmf\$m" *> $null; if ($LASTEXITCODE) { throw "$t failed on $m" } }
    Copy-Item "$vmf\$m.bsp" "$mod\maps" -Force
}
# -hijack passes only the first argument of a command, so anything longer goes through a cfg file.
Set-Content "$mod\cfg\m1_setup.cfg" "sv_cheats 1`ngive weapon_pistol`nent_fire proxy SetPlayerHealth 70`nent_fire cnt SetValue 7"
Set-Content "$mod\cfg\m1_change.cfg" "ent_fire cnt SetValue 3`nent_fire proxy SetPlayerHealth 50"
Set-Content "$mod\cfg\m1_state.cfg" "ent_fire cnt GetValue`nent_fire proxy RequestPlayerHealth`ngetpos`nreport_entities"
Set-Content "$mod\cfg\m1_leave.cfg" "sv_cheats 1`nent_fire exit ChangeLevel"

function Start-Game($cmd) { Start-Process "$Base\hl2.exe" -WorkingDirectory $Base -PassThru -ArgumentList "-game `"$mod`" -windowed -w 1024 -h 768 -novid -condebug -console -dev 1 $cmd" }
function Send($cmd, $ms = 700) { Start-Process "$Base\hl2.exe" -WorkingDirectory $Base -ArgumentList "-game `"$mod`" -hijack $cmd"; Start-Sleep -Milliseconds $ms }
function Get-Loads { if (Test-Path $log) { @(Select-String $log -Pattern 'Redownloading all lightmaps').Count } else { 0 } }
function Wait-Load($before) {
    foreach ($i in 1..120) { if ((Get-Loads) -gt $before) { Start-Sleep 1; return }; Start-Sleep -Milliseconds 250 }
    throw 'Map did not load within 30 seconds'
}
function Go($cmd) { $n = Get-Loads; Send $cmd 200; Wait-Load $n }

$script:failed = 0
function Check($label, $map, $cnt, $hp, $x, $y) {
    $skip = @(Get-Content $log).Count
    Send '+exec m1_state' 1000
    $t = Get-Content $log | Select-Object -Skip $skip
    $pos = [regex]::Match(($t -join "`n"), 'setpos (-?[\d.]+) (-?[\d.]+)')
    $now = (Select-String $log -Pattern '^Map: (\w+)' | Select-Object -Last 1).Matches[0].Groups[1].Value
    $bad = @()
    if ($now -ne $map) { $bad += "map $now" }
    if (-not ($t -match "^cnt=$cnt\s*$")) { $bad += "counter is not $cnt" }
    if (-not ($t -match "^hp=$hp\s*$")) { $bad += "health is not $hp" }
    if (-not $pos.Success -or [math]::Abs([double]$pos.Groups[1].Value - $x) -gt 0.5 -or [math]::Abs([double]$pos.Groups[2].Value - $y) -gt 0.5) { $bad += "position '$($pos.Value)'" }
    foreach ($c in 'prop_physics', 'weapon_pistol') { if (-not ($t -match "^Class: $c \(1\)")) { $bad += "$c count is not 1" } }
    if ($bad) { $script:failed++; "FAIL $label`: $($bad -join ', ')" } else { "ok   $label" }
}

$n = Get-Loads; $game = Start-Game '+sv_cheats 1 +map m1_a'
try {
    Wait-Load $n
    Send '+exec m1_setup' 900;  Check 'initial state' m1_a 7 70 -128 0
    Send '+save m1_test' 1000
    Send '+exec m1_change' 700; Check 'state changed after saving' m1_a 3 50 -128 0
    Go '+load m1_test';         Check 'saved state restored' m1_a 7 70 -128 0
    Go '+exec m1_leave';        Check 'transition: moved by landmark offset, carried items' m1_b other 70 384 256
    Send '+save m1_test' 1000
    Send '+quit' 200; if (-not $game.WaitForExit(10000)) { throw 'Game did not quit' }
    $n = Get-Loads; $game = Start-Game '+load m1_test'; Wait-Load $n
    Check 'post-transition save loaded in a new process' m1_b other 70 384 256
    Go '+exec m1_leave';        Check 'first map remembers its state on return' m1_a 7 70 -128 0
} finally { if (-not $game.HasExited) { Send '+quit' 200; if (-not $game.WaitForExit(8000)) { $game.Kill() } } }
if ($script:failed) { "$($script:failed) check(s) failed"; exit 1 } else { 'All checks passed' }
