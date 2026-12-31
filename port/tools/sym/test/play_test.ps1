# play_test.ps1 - one hidden, muted game from the play folder (make_play.ps1), with the environment of its "Play SYM.cmd": all its rows
# in, the row picked in the BACKSTAGE menu by the scripted pad. Only in one's turn; closes only its own game, by PID.
#   play_test.ps1 -Row "SYM BACKSTAGE" -Name symplay_1 [-Match "TWO ON TWO"] [-Secs 40] [-Tour] [-Play <folder>] [-Out <folder>]
# -Pick: pad script lines for the select screen, played after the row (e.g. "wait 4000","shot select","press RIGHT 150"); the A presses follow.
# -People 110,107: the A presses on the select screen take these men (the game's SVR2011_TEST_PICK; only from a folder under runs\svrtest\).
# -UpdateLog: the per-update log (its "rank:" lines), in the run folder.
# -Tour: the test aid that sends the men through a gate every 6 s. Saves: a new empty folder in the run folder (a first start), never the
# player's and not the play folder's own. Exit: 0 played, 3 not started, 4 stopped for memory, 6 no match or a crash,
# 5 stopped because the player started a game of their own from a play folder.
param([Parameter(Mandatory = $true)][string]$Row, [Parameter(Mandatory = $true)][string]$Name, [int]$Secs = 40, [switch]$Tour, [string]$Match = 'ONE ON ONE',
      [string]$Play = 'E:\SvR2011 Work\sym\play', [string]$Out = 'E:\SvR2011 Work\sym\runs', [string[]]$Pick = @(), [string]$People = '', [switch]$UpdateLog)
$ErrorActionPreference = 'Stop'
$work = 'E:\SvR2011 Work\hctp'
. (Join-Path $PSScriptRoot 'end_run.ps1') -Name $Name   # (the kits' one lock: game_lock.ps1 and Test-LockHeld)
. "$work\tmp\limits.ps1"
. (Join-Path $PSScriptRoot '..\..\hctp\test\light_start.ps1')
function Say($t) { "$(Get-Date -Format HH:mm:ss) $t" }
if (Test-Path "$work\FROZEN.flag") { Say 'NOT STARTED: FROZEN.flag'; exit 3 }
& py (Join-Path $PSScriptRoot 'rows_check.py') (Join-Path $Play 'Mods\Backstage')   # (the game takes 8 rows and drops the rest without a word)
if ($LASTEXITCODE -ne 0) { Say 'NOT STARTED: more than 8 backstage rows'; exit 3 }
if ($People -and "$Play\" -notlike '*\runs\svrtest\*') { Say 'NOT STARTED: -People needs a play folder under runs\svrtest\'; exit 3 }
$run = Join-Path $Out $Name
if (Test-Path -LiteralPath $run) { Say "NOT STARTED: $run is there"; exit 3 }
$until = (Get-Date).AddMinutes(20)
while ($true) {
    $l = Get-Limits
    if ($l.Free -ge $l.Start + 1 -and -not (Test-LockHeld) -and -not (Get-CimInstance Win32_Process -Filter "Name like 'svr2011%'")) { break }
    if ((Get-Date) -gt $until) { Say ('NOT STARTED: free {0:n1} GB, {1}' -f $l.Free, $l.Why); exit 3 }
    Start-Sleep 5
}
try { $token = @(Enter-GameLock "play_test.ps1 $Name")[-1] } catch { Say "NOT STARTED: $_"; exit 3 }
$p = $null; $code = 0; $mark = Join-Path $Play '.svr2011_test'     # (while it runs: a test game, not the player's - test_guard.ps1)
try {
    New-Item -ItemType Directory -Force "$run\ud" | Out-Null
    Get-ChildItem Env: | Where-Object { $_.Name -match '^(SVR2011|SDL|REX)_' } | ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name, $null, 'Process') }
    # Play SYM.cmd's
    Get-Content (Join-Path $Play 'Play SYM.cmd') | Where-Object { $_ -match '^set (\w+)=(.*)$' } | ForEach-Object { $null = $_ -match '^set (\w+)=(.*)$'; [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process') }
    # the test's own: hidden, muted, no mouse, cores 8-15, saves apart, the pad script
    $env:SVR2011_WINDOW_HIDDEN = '1'; $env:SVR2011_WINDOW_BEHIND = '1'; $env:SVR2011_AUDIO_MUTE = '1'; $env:SVR2011_AFFINITY = 'FF00'
    $env:SDL_WINDOW_ACTIVATE_WHEN_SHOWN = '0'; $env:SDL_WINDOW_ACTIVATE_WHEN_RAISED = '0'; $env:SVR2011_NATIVE_WINDOW_POS = '-2600,0'
    $env:SVR2011_USER_DATA = "$run\ud"; $env:SVR2011_INPUT_FILE = "$run\input.txt"
    if ($People) { $env:SVR2011_TEST_PICK = $People }
    if ($UpdateLog) { $env:SVR2011_TEST_HCTP_LOG = "$run\hctp_updates.log" }
    if ($Tour) { $env:SVR2011_TEST_HCTP_ROOF = 'tour' }
    [IO.File]::WriteAllLines("$run\input.txt", [string[]](@('title', 'menu PLAY', "menu $Match", 'menu BACKSTAGE', 'wait 2500', 'shot menu_top', 'press UP 150',
        'wait 1500', 'shot menu_rows', "menu $Row") + $Pick + @('pressuntil A match: rule', 'until replay recorder recording', 'wait 2000', 'stick L 0 32767 900', 'wait 500', 'stick L 32767 0 900')))
    $a = "--log_file=`"$run\game.log`" --log_level=info --audio_mute=true --mnk_mode=false --fullscreen=false --discord_presence=false --p2p_port_mapping=false " +
         "--dbg_out=`"$run`" --dbg_shot=every:5:$([math]::Floor($Secs / 5)) --dbg_quit=$Secs"
    New-Item -ItemType File $mark -ErrorAction SilentlyContinue | Out-Null
    $p = Start-Process (Join-Path $Play 'svr2011_dbg.exe') -WorkingDirectory $Play -ArgumentList $a -PassThru -WindowStyle Minimized
    Say "game PID $($p.Id)"
    $end = (Get-Date).AddSeconds($Secs + 420); $low = 99
    while (-not $p.HasExited) {
        Start-Sleep 3; $l = Get-Limits; $low = [Math]::Min($low, $l.Free)
        if (Test-Listed $p.Id) { $end = $end.AddSeconds(3); continue }     # (held by Port Control: wait)
        if ($l.Free -lt $l.Stop) { Say ('STOPPED for memory at {0:n1} GB' -f $l.Free); $code = 4; break }
        if (Get-CimInstance Win32_Process -Filter "Name like 'svr2011%'" | Where-Object { $_.ProcessId -ne $p.Id -and $_.ExecutablePath -like '*\sym\play*' }) {
            Say 'STOPPED: the player has a game open'; $code = 5; break
        }
        if ((Get-Date) -gt $end) { Say 'STOPPED: time is up'; $code = 6; break }
    }
} finally {
    if ($p -and -not $p.HasExited -and -not (Test-Listed $p.Id)) { Stop-Process -Id $p.Id -Force }
    Remove-Item $mark -Force -ErrorAction SilentlyContinue
    Exit-GameLock $token
}
Say ('ended, lowest free commit {0:n1} GB' -f $low)
if (-not $code -and -not (Select-String -LiteralPath "$run\game.log" -Pattern 'replay recorder recording' -SimpleMatch -Quiet)) { $code = 6; Say 'no match started' }
& py (Join-Path $PSScriptRoot 'queue_check.py') $run   # (the draw commands' buffer: tell Main and Limit Breaking at once on a hit)
Get-ChildItem $run -Filter *.png | ForEach-Object Name
exit $code
