# room.ps1 - one HCTP backstage room or world in a hidden, muted debug game, with a report.
#
#   room.ps1 -Room hctp30 [-Mode walk|ai|idle|door|script] [-Secs 60] [-ShotEvery 5 (seconds; 0.2 for scenes)] [-StateEvery 6]
#            [-Start "x,z,deg[,y];x,z,deg[,y]"] [-Park "x,z"] [-Script <steps file>] [-Env "NAME=v;NAME2=v"]
#            [-P1 EDGE] [-P2 KANE] [-Exe <svr2011_dbg.exe>] [-Name <run name>] [-GameArg "--opt=v",...]
#            [-View <name in tests\views.txt> | "ex,ey,ez,tx,ty,tz"] [-NoLock]
#            [-Arena 78 | -1 (none forced: a session whose later match is in the ring - arena 78 under a ring rule
#            hung in a backstage throw no bank had, symafter_s3, 23 Dec)]
# Game folder: always the main checkout's runs\svrtest\game2 (svrtest --slot 2) - the HCTP job's one folder (Main's
# terms, 17 Dec); no other. Test cores 8-15 (SVR2011_AFFINITY=FF00); game2's svr2011.toml gets a top-level
# online_server on the dead local address (test_guard's) - never the live server.
# Refuses to start unless rexffmpeg.dll and rexmspack.dll are beside -Exe (rexruntime.dll needs them: without them
# the game stops at a hidden "DLL not found" box - 7 such starts on 17 Dec) and beside game2's exe after the copy.
#
# -Room: an item built by build_mods.sh (hctp30..hctp36, hctpworld, hctpfountain) or a mod folder.
# -Mode: walk   = person 1 on the scripted pad walks a fixed pattern (each of 8 ways: into the wall, along it both
#                 ways, back); person 2 is a CPU - pin him with -Park x,z (SVR2011_TEST_HCTP_PARK1, at y 0: a ground
#                 corner away from the walk; the pinned CPU still tries moves and climbs, so his own flags are noise;
#                 test_match's ports=0,1 left him a CPU on 17 Dec - the select screen's CPU pick keeps its AI flag);
#        ai     = both CPU (--cpu all), nobody touches the pad;
#        idle   = person 1 on the pad, the pad does nothing;
#        door   = walk + SVR2011_TEST_HCTP_ROOF=tour (the game takes a door every 6 s: worlds);
#        script = person 1 plays -Script (script_input.h steps: stick L x y ms, press X, wait ms ...).
# Stick: right = -x, up = -z (the camera on +z).  -Park auto: roomdata.py's free ground place.  -Start: the manifest's start= for this run (start places).
# Runs through the MAIN checkout's svrtest.ps1 (match through the menus, --slot 2, the dbg exe copy) under E:\SvR2011 Work\hctp\GAME.lock,
# with SVR2011_TEST_BACKSTAGE_MODS=1, SVR2011_TEST_BACKSTAGE_ROW=<the mod's row>, SVR2011_TEST_RULE=1B+area.
# Shots: the game's own (dbg_shot, from the GPU); states: dbg_state_clock every -StateEvery match frames (the
# wrestlers' position, motion, root: watch.py reads them). The run folder is moved to E:\SvR2011 Work\hctp\runs\<name>.
# Prints: match started, frame rate, crash, the hctp: log lines, the shots; writes summary.json in the run folder.
param([Parameter(Mandatory = $true)][string]$Room, [string]$Mode = "walk", [int]$Secs = 60, [double]$ShotEvery = 5,
      [int]$StateEvery = 6, [string]$Start = "", [string]$Park = "", [string]$Script = "", [string]$Env = "",
      [string]$P1 = "EDGE", [string]$P2 = "KANE", [string]$Exe = $(throw "name the build: -Exe <folder>\svr2011_dbg.exe (no default: an old one was tested unnoticed)"),
      [string]$Name = "", [string[]]$GameArg = @(), [string]$View = "", [int]$Arena = 78, [switch]$NoLock)
$ErrorActionPreference = "Stop"
$work = "E:\SvR2011 Work\hctp"
$frozenFlag = Join-Path $work "FROZEN.flag"
if (Test-Path $frozenFlag) { throw "room.ps1: $frozenFlag is there (a game froze) - the queue is stopped: $(Get-Content $frozenFlag)" }
$main = "D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\port"
. (Join-Path $PSScriptRoot "light_start.ps1")
Wait-DiskCalm
$svrtest = Get-LightSvrtest $main $work
$inv = [Globalization.CultureInfo]::InvariantCulture

# ---- the mod: a copy with this run's start places
$src = if (Test-Path (Join-Path $Room "manifest.txt")) { $Room } else { Join-Path $(if ($env:HCTP_MODS) { $env:HCTP_MODS } else { "$work\mods_b43" }) $Room }   # (HCTP_MODS names the set; without it mods_b43, which goes with exe_b42)
if (-not (Test-Path (Join-Path $src "manifest.txt"))) { throw "room.ps1: no mod $Room (build it: sh build_mods.sh $Room)" }
$env:HCTP_KIT_SHARED = Split-Path $src   # (the shared _hctp_* folders lie beside the original, not beside the run's copy; light_start.ps1)
$item = Split-Path $src -Leaf
$runMod = Join-Path $work "runmod\$item"
if (Test-Path $runMod) { Remove-Item -Recurse -Force $runMod }
New-Item -ItemType Directory -Force (Split-Path $runMod) | Out-Null
Copy-Item -Recurse $src $runMod
$man = Join-Path $runMod "manifest.txt"
$lines = @(Get-Content $man)
if ($Start) { $lines = @($lines | Where-Object { $_ -notmatch '^start=' }) + "start=$Start" }
if ($Start) { [IO.File]::WriteAllLines($man, [string[]]$lines) }  # (else the copy keeps its time: Test-SameMods)
$row = (($lines | Where-Object { $_ -match '^row=' }) -replace '^row=', '').Trim()
$area = [int]((($lines | Where-Object { $_ -match '^area=' }) -replace '^area=', '').Trim())
$rule = "{0:X2}" -f (0x1B + $area)

# (-Park auto: a free ground place away from the fight box centre - roomdata.py park)
if ($Park -eq "auto") {
    $Park = (& py (Join-Path $PSScriptRoot "roomdata.py") park $runMod | Select-Object -Last 1).Trim()
    Write-Host "park: $Park"
}

# ---- the input
$walkDirs = 0..7 | ForEach-Object { $_ * 45 }
function StickTo([double]$deg, [int]$ms) {
    # world way (dx, dz) = (cos, sin) of deg; stick x = -dx, stick y = -dz
    $r = $deg * [math]::PI / 180
    $sx = [int](-[math]::Cos($r) * 32767); $sy = [int](-[math]::Sin($r) * 32767)
    "stick L $sx $sy $ms"
}
$steps = @("until replay recorder recording", "wait 1500")
switch ($Mode) {
    { $_ -in "walk", "door" } {
        $t = 0
        while ($t -lt $Secs * 1000) {
            foreach ($d in $walkDirs) {
                $steps += (StickTo $d 4000), (StickTo ($d + 90) 3000), (StickTo ($d - 90) 6000), (StickTo ($d + 90) 3000), (StickTo ($d + 180) 4000)
                $t += 20000
                if ($t -ge $Secs * 1000) { break }
            }
        }
    }
    "script" { if (-not (Test-Path $Script)) { throw "room.ps1: -Mode script needs -Script <file>" }; $steps += @(Get-Content $Script) }
    "ai" { if ($Script) { $steps += @(Get-Content $Script) } }   # (an AI match can still take pad steps: the end screen's buttons)
    default { }
}
if ($Mode -eq "door") { $Env = ($Env, "SVR2011_TEST_HCTP_ROOF=tour" | Where-Object { $_ }) -join ';' }

# (-View <name in tests\views.txt> or "ex,ey,ez,tx,ty,tz": a fixed camera, SVR2011_TEST_HCTP_VIEW - builds with it)
if ($View) {
    if ($View -notmatch '^[-0-9.,]+$') {
        $vl = Get-Content (Join-Path $PSScriptRoot "tests\views.txt") | Where-Object { $_ -match "^$([regex]::Escape($View))\s" } | Select-Object -First 1
        if (-not $vl) { throw "room.ps1: no view '$View' in tests\views.txt" }
        $w = ($vl -split '\s+')
        $View = "$($w[2]),$($w[3])"
    }
    $Env = ($Env, "SVR2011_TEST_HCTP_VIEW=$View" | Where-Object { $_ }) -join ';'
}

# ---- the exe copy, its DLLs, the game folder's settings, and the lock
# (the lock first, in one step, before anything in game2 is changed: game_lock.ps1, 25 Dec)
$lockToken = ""
if (-not $NoLock) { . (Join-Path $PSScriptRoot "game_lock.ps1"); $lockToken = Enter-GameLock "room.ps1 $Name $Room" }
trap { if ($lockToken) { Exit-GameLock $lockToken }; break }
$Slot = "2"
if (-not (Test-Path $Exe)) { throw "room.ps1: no $Exe (copy the dbg build with its DLLs there)" }
$exeDir = Split-Path $Exe -Parent
$needDlls = "rexruntime.dll", "rexgpu-xenos.dll", "rexffmpeg.dll", "rexmspack.dll"
$missing = @($needDlls | Where-Object { -not (Test-Path (Join-Path $exeDir $_)) })
if ($missing) { throw "room.ps1: $($missing -join ', ') not beside $Exe - no game started (the game would stop at a 'DLL not found' box)" }
$game2 = Join-Path $main "runs\svrtest\game$Slot"
$toml2 = Join-Path $game2 "svr2011.toml"
if (Test-Path $toml2) {
    . (Join-Path $main "tools\test_guard.ps1")
    $t = [IO.File]::ReadAllText($toml2)
    if ($t -notmatch '(?m)^\s*online_server\s*=') { [IO.File]::WriteAllText($toml2, "online_server = `"$SvrDeadServer`"`r`n" + $t) }
}
$env:SVR2011_AFFINITY = $(if (Get-Process ninja, cl, link, lld-link, clang-cl, 'clang++', clang -ErrorAction SilentlyContinue) { "0F00" } else { "FF00" })
$name = if ($Name) { $Name } else { "hctp_{0}_{1}_{2}" -f $item, $Mode, (Get-Date -Format "HHmmss") }
$outRoot = Join-Path $work "runs"
New-Item -ItemType Directory -Force $outRoot | Out-Null
$proc = $null; $gamePid = 0; $runDir = $null
try {
    # ---- the environment (inherited by svrtest and its game)
    $env:SVR2011_TEST_BACKSTAGE_MODS = "1"
    $env:SVR2011_TEST_BACKSTAGE_ROW = $row
    # (the core's per-update fighter log, src/hctp/log.cpp: to a file of this run's, moved into the run folder after)
    $ulog = Join-Path $outRoot "$name.hctp_updates.log"
    $env:SVR2011_TEST_HCTP_LOG = $ulog
    $env:SVR2011_TEST_HCTP_PARK1 = $Park
    $env:SVR2011_TEST_HCTP_ROOF = $null
    # (every test switch of an earlier run in this shell goes first: PICKUP leaked into a door run on 18 Dec, b12_doorsA)
    Get-ChildItem Env: | Where-Object { $_.Name -like "SVR2011_TEST_HCTP_*" -and $_.Name -notin "SVR2011_TEST_HCTP_LOG", "SVR2011_TEST_HCTP_PARK1" } |
        ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name, $null, "Process") }
    $env:SVR2011_TEST_EXTRA_PAD = $null
    foreach ($kv in ($Env -split ';' | Where-Object { $_ -match '=' })) {
        $k, $v = $kv -split '=', 2; [Environment]::SetEnvironmentVariable($k.Trim(), $v, "Process")
    }
    $clock = (1..([math]::Floor($Secs * 60 / $StateEvery)) | ForEach-Object { $_ * $StateEvery }) -join ','
    $args_ = @("match", "--exe", $Exe, "--slot", $Slot, "--p1", $P1, "--p2", $P2, "--rule", $rule, "--arena", "$Arena",
               "--mods", $runMod, "--userdata", (Join-Path $work "ud"), "--name", $name, "--wait", "300",
               "--shots", "every:$($ShotEvery.ToString([Globalization.CultureInfo]::InvariantCulture))s:$([math]::Floor($Secs / $ShotEvery))", "--quit", "$($Secs)s",
               "--arg", "--dbg_state_clock=$clock")
    foreach ($ga in ($GameArg -split ",")) { $args_ += "--arg", $ga }   # (-GameArg "--resolution_scale=1": smaller shots for dense runs)
    if ($Mode -eq "ai") { $args_ += "--cpu", "all" }
    $stdout = Join-Path $outRoot "$name.svrtest.txt"
    $args_ += "--keep"; $frozenFault = $false
    if (Test-SameMods $game2 @($runMod) $Exe $work) { $args_ += "--keep-mods"; Write-Host "mods: kept, nothing copied" } else { Write-Host "mods: copied" }
    $argLine = ($args_ | ForEach-Object { if ($_ -match '[\s"]' -or $_ -eq '') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } }) -join ' '
    $proc = Start-Process powershell -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$svrtest`" $argLine" -PassThru -WindowStyle Hidden -RedirectStandardOutput $stdout -RedirectStandardError "$stdout.err"
    # ---- the run's folder, then the input once the game booted
    $deadline = (Get-Date).AddSeconds(240)
    while (-not $runDir -and (Get-Date) -lt $deadline -and -not $proc.HasExited) {
        $runDir = Get-ChildItem (Join-Path $main "runs\svrtest") -Directory -Filter "*_$name" -ErrorAction SilentlyContinue | Select-Object -Last 1
        Start-Sleep -Milliseconds 500
    }
    if ($runDir) {
        $log = Join-Path $runDir.FullName "game.log"
        $gm = @($needDlls | Where-Object { -not (Test-Path (Join-Path $game2 $_)) })
        if ($gm) { Write-Warning "room.ps1: $($gm -join ', ') missing in $game2 after svrtest's copy - stopping the run"; Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
        # (after svrtest's own "route match" - the menus to the match SVR2011_TEST_MATCH names; --boot's straight-in match
        # stopped at "fast start: gave up skipping" with this save, 17 Dec)
        $inp = Join-Path $runDir.FullName "input.txt"
        while ((Get-Date) -lt $deadline -and -not $proc.HasExited -and -not ((Test-Path $inp) -and (Select-String -Path $inp -Pattern "route match" -SimpleMatch -Quiet))) { Start-Sleep -Milliseconds 300 }
        if ($steps.Count -gt 2 -or $Mode -ne "ai") { Add-Content (Join-Path $runDir.FullName "input.txt") ("`n" + ($steps -join "`n") + "`n") }
        # the game's PID: the exe in game2 started after this run's folder
        $exeName = Split-Path $Exe -Leaf
        for ($k = 0; $k -lt 60 -and -not $gamePid; $k++) {
            $g = Get-CimInstance Win32_Process -Filter "Name = '$exeName'" | Where-Object { $_.CommandLine -like "*$name*" } | Select-Object -First 1
            if ($g) { $gamePid = [int]$g.ProcessId } else { Start-Sleep -Milliseconds 500 }
        }
    }
    # ---- the rooms' shared folders (_hctp_music, _hctp_weapons): no manifest, so svrtest doesn't copy it - put it
    # beside the room in game2's Mods\Backstage once the game runs (svrtest refreshed Mods before starting it; the
    # room loads after the menus)
    if ($gamePid) { Sync-Shared (Split-Path $src) $game2 }
    # ---- freeze check (Main, 18 Dec: something suspended new processes 02:40-06:44): 30 s after the game's start its
    # CPU time must rise and not all threads be suspended. On Port Control's list: wait. Not on it: FROZEN.flag, queue stops, the game is left alone
    if ($gamePid) {
        $gp = Get-Process -Id $gamePid -ErrorAction SilentlyContinue
        if ($gp) {
            $wait = 30 - ((Get-Date) - $gp.StartTime).TotalSeconds
            if ($wait -gt 0) { Start-Sleep -Seconds ([int][math]::Ceiling($wait)) }
            $gp.Refresh(); $c1 = $gp.TotalProcessorTime.TotalSeconds; Start-Sleep -Seconds 5; $gp.Refresh()
            if (-not $gp.HasExited) {
                $c2 = $gp.TotalProcessorTime.TotalSeconds
                $th = @($gp.Threads); $susp = @($th | Where-Object { $_.ThreadState -eq 'Wait' -and $_.WaitReason -eq 'Suspended' }).Count
                $why = "PID $gamePid started $($gp.StartTime.ToString('HH:mm:ss')): CPU $([math]::Round($c1,1)) -> $([math]::Round($c2,1)) s in 5 s, $susp of $($th.Count) threads suspended"
                if (Test-Listed $gamePid) { Write-Host "freeze check: held by Port Control - waiting ($why)" }
                elseif ($c2 - $c1 -lt 0.05 -or $susp -ge $th.Count) {
                    # (the list may be written a moment after the freeze: look again for a minute)
                    $held = $false; for ($k = 0; $k -lt 12 -and -not $held; $k++) { Start-Sleep 5; $held = (Test-Listed $gamePid) -or -not (Test-Suspended $gamePid) }
                    if ($held) { Write-Host "freeze check: held by Port Control or running again ($why)" }
                    else {
                        $frozenFault = $true
                        Set-Content -Path $frozenFlag -Value "$name $(Get-Date -Format s) FROZEN, not on Port Control's list: $why"
                        Write-Warning "room.ps1: game FROZEN and not on Port Control's list - $why - left as it is; queue stops: tell the coordinator"
                    }
                } else { Write-Host "freeze check: runs - $why" }
            }
        }
    }
    # (the time a game is held by Port Control doesn't count; --keep: svrtest's own --wait never stops it)
    $left = $Secs + 600; $heldSecs = 0
    while (-not $frozenFault -and $left -gt 0) {
        $up = $gamePid -and (Get-Process -Id $gamePid -ErrorAction SilentlyContinue)
        if (-not $up -and $proc.HasExited) { break }
        Start-Sleep 5
        if ($up -and ((Test-Listed $gamePid) -or (Test-Suspended $gamePid))) { $heldSecs += 5 } else { $left -= 5 }
    }
} finally {
    if (-not $frozenFault -and $gamePid -and -not (Test-Listed $gamePid) -and (Get-Process -Id $gamePid -ErrorAction SilentlyContinue)) { Stop-Process -Id $gamePid -Force -ErrorAction SilentlyContinue }
    if ($proc -and -not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
    if (-not $NoLock) { Exit-GameLock $lockToken }
    foreach ($v in "SVR2011_TEST_BACKSTAGE_MODS", "SVR2011_TEST_BACKSTAGE_ROW", "SVR2011_TEST_HCTP_LOG", "SVR2011_TEST_HCTP_PARK1", "SVR2011_TEST_HCTP_ROOF", "SVR2011_TEST_EXTRA_PAD", "SVR2011_TEST_HCTP_VIEW") { [Environment]::SetEnvironmentVariable($v, $null, "Process") }
    Get-ChildItem Env: | Where-Object { $_.Name -like "SVR2011_TEST_HCTP_*" } | ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name, $null, "Process") }
    foreach ($kv in ($Env -split ';' | Where-Object { $_ -match '=' })) { [Environment]::SetEnvironmentVariable(($kv -split '=', 2)[0].Trim(), $null, "Process") }   # (every -Env switch, e.g. SOUND_LOG, CAM_LR)
}

# ---- move the run (by its exact name) to E:, report
if (-not $runDir) { Write-Host "room.ps1: no run folder appeared - svrtest said:"; Get-Content $stdout, "$stdout.err" -ErrorAction SilentlyContinue; exit 1 }
$dest = Join-Path $outRoot $name
Start-Sleep -Seconds 1
# (a run of the same name is replaced - else Move-Item put the new run inside the old folder, 17 Dec)
if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Recurse -Force }
Move-Item $runDir.FullName $dest
Move-Item $stdout, "$stdout.err" $dest -ErrorAction SilentlyContinue
if ($ulog -and (Test-Path $ulog)) { Move-Item $ulog (Join-Path $dest "hctp_updates.log") -ErrorAction SilentlyContinue }
[IO.File]::WriteAllLines((Join-Path $dest "steps.txt"), [string[]]$steps)
Show-Build "at the end"
$log = Join-Path $dest "game.log"
$L = if (Test-Path $log) { @(Get-Content $log) } else { @() }
$result = $null
try { $result = Get-Content (Join-Path $dest "result.json") -Raw | ConvertFrom-Json } catch { }
$started = [bool]($L | Where-Object { $_ -match 'frame rate: replay recorder recording' })
$row_ok = [bool]($L | Where-Object { $_ -match "backstage area '" })
# (a hole of over 10 s in the log during the match: frozen or stalled - the run's timings are wrong: not run)
$hole = 0; $prevT = $null; $on = $false
foreach ($ln in $L) { if ($ln -match 'match starts|replay recorder recording') { $on = $true }   # (never $l: PowerShell takes it for $L)
    if ($on -and $ln -match '^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)') { $t = [datetime]$Matches[1]; if ($prevT) { $hole = [Math]::Max($hole, ($t - $prevT).TotalSeconds) }; $prevT = $t } }
if ($hole -gt 10) { Write-Host "NOT RUN: the log stops for $hole s during the match (frozen or stalled) - repeat it" }
$states = @(Get-ChildItem $dest -Filter "state_clock_*.json" | Sort-Object Name)
# (frame rate: the log's 5-second "fps: N avg" lines after the match started - the state dumps cost frames: every 6
# match frames took 60 down to ~47 in room 30, every 300 left it at 58-60; so -StateEvery 6 runs say little on fps)
$inMatch = $false
$fps = @($L | ForEach-Object { if ($_ -match 'frame rate: replay recorder recording') { $inMatch = $true }; if ($inMatch -and $_ -match '\] fps: ([0-9.]+) avg') { [double]$Matches[1] } })
$worst = @($L | ForEach-Object { if ($_ -match '\] fps: .*worst frame ([0-9.]+) ms') { [double]$Matches[1] } } | Sort-Object -Descending | Select-Object -First 1)
$crashes = @(); if ($result) { $crashes = @($result.crashes) }
$crashLines = @($L | Where-Object { $_ -match 'crash|access violation|unhandled exception|world update stuck' } | Select-Object -First 5)
$quit = [bool]($L | Where-Object { $_ -match 'SVRDBG: quit' })
$hctp = @($L | Where-Object { $_ -match '\] hctp: ' -and $_ -notmatch 'motion key|T22 search|wall switch|input \+48' } | ForEach-Object { ($_ -split '\] hctp: ', 2)[1] })
$shots = @(Get-ChildItem $dest -Filter "shot_*.png" | Sort-Object Name | ForEach-Object { $_.FullName })
$sorted = $fps | Sort-Object
$sum = [ordered]@{
    room = $item; mode = $Mode; secs = $Secs; folder = $dest; row_used = $row_ok; match_started = $started
    reached_quit = $quit; crashed = [bool]($crashes -or $crashLines -or ($started -and -not $quit))
    crash_files = $crashes; crash_lines = $crashLines
    fps_median = $(if ($sorted) { $sorted[[int]($sorted.Count / 2)] } else { $null }); fps_min = $(if ($sorted) { $sorted[0] } else { $null }); worst_frame_ms = $(if ($worst) { $worst[0] } else { $null }); state_every = $StateEvery
    states = $states.Count; shots = $shots.Count; why = $(if ($result) { $result.why } else { "" })
    hctp_lines = $hctp.Count
}
$sum | ConvertTo-Json -Depth 3 | Set-Content (Join-Path $dest "summary.json") -Encoding UTF8
Write-Host ("room {0} mode {1}: row used {2}, match started {3}, reached quit {4}, crash {5}, fps median {6} min {7}, {8} states, {9} shots" -f `
    $item, $Mode, $row_ok, $started, $quit, $sum.crashed, $sum.fps_median, $sum.fps_min, $states.Count, $shots.Count)
Write-Host ("  (fps from the log's 5 s lines; worst frame {0} ms; a state dump every {1} frames costs frames)" -f $sum.worst_frame_ms, $StateEvery)
if ($crashes) { Write-Host "crash files: $($crashes -join ', ')" }
foreach ($c in $crashLines) { Write-Host "  log: $c" }
if ($sum.why) { Write-Host "svrtest: $($sum.why)" }
Write-Host "hctp: lines ($($hctp.Count)):"
$hctp | Group-Object | Sort-Object Count -Descending | Select-Object -First 40 | ForEach-Object { Write-Host ("  {0,4} x {1}" -f $_.Count, $_.Name) }
Write-Host "shots: $dest\shot_*.png ($($shots.Count))"
Write-Host "folder: $dest"
