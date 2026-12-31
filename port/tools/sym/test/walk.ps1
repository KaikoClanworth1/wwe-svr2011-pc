# walk.ps1 - one SYM room or world in the HCTP kit's hidden, muted test game (room.ps1), with what that runner leaves out:
#   - waits for memory (Get-Limits, a minute in a row; more beside a compile) and until no other game and no SYM converter runs;
#   - goes on looking until our game is up: another game that starts first sends us back to waiting;
#   - closes only its own game, by PID, when free commit goes under the limit (never one that Port Control holds);
#   - puts _sym_music beside the room in the test game's Mods\Backstage and takes it away after.
#   walk.ps1 -Room <mod folder> -Name <run name> [-Secs 60] [-Mode walk|door|ai|idle|script] [-WaitMin 45] [-More "<more of room.ps1's options>"]
#   - counts another kit's starter as a game too, and closes our own game at once when game2 holds another exe or not our room (m6_furn, 25 Dec:
#     HCTP's played_start.ps1 took no GAME.lock then; both starts copied into game2 in the same second). The lock is game_lock.ps1's, for all kits
# Exit: 0 ran, 3 never started, 4 stopped for memory, 5 stopped for the player's game, 7 another start got into game2.
param([Parameter(Mandatory = $true)][string]$Room, [Parameter(Mandatory = $true)][string]$Name, [int]$Secs = 60, [string]$Mode = 'walk',
      [int]$WaitMin = 45, [string]$More = '', [string]$Exe = 'E:\SvR2011 Work\sym\exe_s2\svr2011_dbg.exe')
if ($env:SYM_WAIT_MIN) { $WaitMin = [int]$env:SYM_WAIT_MIN }
if ($env:SYM_WALK_MORE) { $More = "$More $env:SYM_WALK_MORE" }   # (symtest.py's, with their quotes)
$work = 'E:\SvR2011 Work\hctp'; $want = 'E:\SvR2011 Work\sym\GAME_WANTED.flag'
$kit = Join-Path $PSScriptRoot '..\..\hctp\test'
if ($env:SYM_KIT) { $kit = $env:SYM_KIT }   # (another copy of the kit's folder, read only: e.g. one whose room.ps1 has -Arena)
$bs = 'D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\port\runs\svrtest\game2\Mods\Backstage'
. "$work\tmp\limits.ps1"
. (Join-Path $kit 'light_start.ps1')
. (Join-Path $PSScriptRoot 'end_run.ps1') -Name $Name   # (the run's own lock: noted as it is made, taken away if the run was stopped before it could)
function Say($t) { "$(Get-Date -Format HH:mm:ss) $t" }
function Games { @(Get-CimInstance Win32_Process -Filter "Name like 'svr2011%' and not Name like '%Mod Maker%'") }
# (a kit's scripts, from the copying to the end of its game; never this process or the ones above it, whose lines name them too)
function Starters {
  $all = @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'"); $mine = @(); $i = $PID
  while ($i -and $mine -notcontains $i) { $mine += $i; $i = ($all | Where-Object ProcessId -eq $i | Select-Object -First 1).ParentProcessId }
  @($all | Where-Object { $mine -notcontains $_.ProcessId -and $_.CommandLine -match '-File\s+"?[^"]*[\\/](svrtest\w*|played_start|room|play_test)\.ps1' -and $_.CommandLine -notmatch 'sym-rooms_e9t' })
}
function Test-Game2 {   # -> '' or what is wrong with the folder our game started in
  $want = (Split-Path $Room -Leaf); $exe2 = Join-Path (Split-Path (Split-Path $bs)) 'svr2011_dbg.exe'
  if (-not (Test-Path (Join-Path $bs $want))) { return "$want is not in Mods\Backstage" }
  if ((Get-FileHash -LiteralPath $exe2).Hash -ne (Get-FileHash -LiteralPath $Exe).Hash) { return 'the exe is not ours' }
  ''
}
function Converters { @(Get-CimInstance Win32_Process -Filter "Name like 'py%'" | Where-Object { $_.CommandLine -match 'tools[\\/]+sym[\\/]+(build_(room|world)|sym_\w+|shots)\.py' }) }
$end = (Get-Date).AddMinutes($WaitMin); $code = 0
try {
while ($true) {
  # ---- wait for a clear minute
  $good = 0; $told = ''
  while ($good -lt 5) {
    $l = Get-Limits; $g = @(Games).Count + @(Starters).Count; $c = @(Converters).Count;   # (@: one process alone has no Count)
    $k = Test-LockHeld
    # (beside a compile Get-Limits asks 12 GB: enough, hctp-baseline 24 Dec; without one 1 more)
    $clear = $l.Free -ge [double]("0" + $env:SYM_START_GB) -and $l.Free -ge $l.Start + $(if ($l.Why -like '*compilers 0') { 1 } else { 0 }) -and -not $g -and -not $c -and -not $k
    if ($clear) { $good++ } else { $good = 0 }
    # (only a converter in the way, or nothing: the rebuild's gate starts no further part while the flag is there)
    if ($l.Free -ge $l.Start - 2 -and -not $g -and -not $k) { Set-Content $want $Name } else { Remove-Item $want -ErrorAction SilentlyContinue }
    $t = 'start limit {0} GB, games {1}, converters {2}, lock {3}' -f $l.Start, $g, $c, $k
    if (-not $clear -and $t -ne $told) { $told = $t; Say ('waits: free {0:n1}, {1}, {2}' -f $l.Free, $t, $l.Why) }
    if ((Get-Date) -gt $end) { Say 'NOT STARTED: waited long enough'; exit 3 }
    if ($good -lt 5) { Start-Sleep 12 }
  }
  Say ('start, free {0:n1} GB, {1}' -f $l.Free, $l.Why)
  $out = "E:\SvR2011 Work\sym\out\$Name.txt"
  $a = "-NoProfile -ExecutionPolicy Bypass -File `"$kit\room.ps1`" -Room `"$Room`" -Mode $Mode -Secs $Secs -ShotEvery $(if ($env:SYM_SHOT_EVERY) { $env:SYM_SHOT_EVERY } else { 5 }) -Exe `"$Exe`" -Name $Name $More"
  $p = Start-Process powershell -ArgumentList $a -PassThru -WindowStyle Hidden -RedirectStandardOutput $out -RedirectStandardError "$out.err"
  $low = 99; $game = 0; $music = $false; $again = $false; $noted = $false
  while (-not $p.HasExited) {
    $l = Get-Limits; $low = [Math]::Min($low, $l.Free)
    if (-not $noted) { $noted = Write-OwnLock $Name $p }
    if (-not $game) {
      $all = Games
      $own = $all | Where-Object { $_.CommandLine -like "*$Name*" } | Select-Object -First 1
      if ($own) { $game = [int]$own.ProcessId; Remove-Item $want -ErrorAction SilentlyContinue; Say "game PID $game"
        if ($l.Why -notlike '*compilers 0') { try { (Get-Process -Id $game).ProcessorAffinity = 0xF00; Say 'cores 8-11, beside a compile' } catch { Say "cores: $_" } } }
      elseif (-not (Test-LockHeld) -and (@($all).Count -or $l.Free -lt $l.Start)) {   # (room.ps1 still waits for the disk: nothing to undo)
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; $again = $true
        Say ('back to waiting: other games {0}, free {1:n1} GB' -f @($all).Count, $l.Free); break
      }
    }
    if ($game -and -not $music) {
      $bad = Test-Game2
      if ($bad) { $music = $true; $code = 7; Say "STOPPED: ANOTHER START GOT INTO GAME2: $bad"; Stop-Process -Id $game -Force -ErrorAction SilentlyContinue; continue }
    }
    if ($game -and -not $music) {   # (svrtest has filled Mods by now; the room loads after the menus)
      $music = $true
      $rows = & py (Join-Path $PSScriptRoot 'rows_check.py') $bs $(if ($env:SYM_ROWS48) { '--48' } elseif ($env:SYM_USE -eq 'A') { '--shared' })   # (the game takes 8 rows and drops the rest without a word)
      if ($LASTEXITCODE -ne 0) { $rows; Say 'STOPPED: more than 8 backstage rows'; $code = 3; Stop-Process -Id $game -Force -ErrorAction SilentlyContinue; continue }
      $m = Join-Path (Split-Path $Room) '_sym_music'
      if (Test-Path $m) { Sync-Mod $m (Join-Path $bs '_sym_music'); Say 'music: _sym_music is in' }
    }
    # (hctp-baseline, 27 Dec 05:36, in place of its flat 8 GB: Main's limits at every look, 8 GB with somebody at the PC, 4 when nobody has touched it for 10 minutes)
    if ($game -and -not $code -and $l.Free -lt $l.Stop -and (Get-Process -Id $game -ErrorAction SilentlyContinue) -and -not (Test-Listed $game)) {
      Say ('STOPPED for memory at {0:n1} GB (limit {1})' -f $l.Free, $l.Stop); Stop-Process -Id $game -Force; $code = 4
    }
    # (the player has started a game of their own from a play folder: ours makes way at once)
    if ($game -and -not $code -and (Games | Where-Object { $_.ExecutablePath -like '*\sym\play*' }) -and -not (Test-Listed $game)) {
      Say 'STOPPED: the player has a game open'; $code = 5; Stop-Process -Id $game -Force -ErrorAction SilentlyContinue
    }
    Start-Sleep 3
  }
  if (-not $again) { break }
}
} finally {
  Remove-Item $want -ErrorAction SilentlyContinue
  if ($p -and $p.HasExited) { Clear-OwnLock $Name }
}
if ($music -and $code -ne 7 -and -not (Games) -and (Test-Path "$bs\_sym_music")) { Remove-Item -Recurse -Force "$bs\_sym_music" }
Say ('ended, lowest free commit {0:n1} GB' -f $low)
& py (Join-Path $PSScriptRoot 'queue_check.py') "$work\runs\$Name"   # (the draw commands' buffer: tell Main and Limit Breaking at once on a hit)
Get-Content $out, "$out.err"
exit $code
