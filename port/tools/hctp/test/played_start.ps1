# played_start.ps1 - a match started as the user starts it (22 Dec 2026): PLAY -> ONE ON ONE -> BACKSTAGE -> the HCTP row,
# player 1 on the (scripted) pad, the opponent the COM. No test aid that changes play: only the mods switch, the
# per-update log (passive) and shots. The game stays up; played.py drives it (pad only); end it with played.py quit.
#   played_start.ps1 -Name p1 [-Row "HCTP BACKSTAGE"] [-ShotEvery 1] [-Exe <svr2011_dbg.exe>]
# -Easy: DIFFICULTY EASY (user data ud_easy, set by hand in MATCH OPTIONS) and the CPU tab's own settings turned down (reversals, damage, pins, weapons 0) - for object tests; never for
# questions about what the COM does.
# -Mods hctpworld -NoMusic -ShotEvery 0: the light form (little to copy to and write on D:; only the script's own shots).
# -Set mods_b29: the mods folder under the work folder (default: see param). -Shared <folder under it>: _hctp_weapons and _hctp_music from there instead.
# -First "<step>","<step>": pad steps from the first moment (the COM strikes within a second of the start).
# -Before: steps in the main menu first (e.g. "wait 70000"). -Env "NAME=v;NAME2=v": log switches only, no play aids.
# -Menu "TRIPLE THREAT" / "FATAL-4-WAY" / "6-MAN" / "TWO ON TWO": that BACKSTAGE submenu (their rules 0x70-0x76, one per area).
# -GameArg "--backstage_normal=true": settings of the game for this run.
# -VsShot: three shots of the screen before the match (vs1-vs3).
# HCTP_RING=NORMAL MATCH: a match in the ring instead of BACKSTAGE (with -Until 'match: rule' and -First for the pad; no drv.py there).
# HCTP_MENU2=HCTP (or SYM) in the environment: the second level of BACKSTAGE, from build 47 on (45 and older, and SYM's exe_s9: unset).
# -Until: the log text that ends the A presses (default: the rule of a one on one / of the others).
# Hidden, muted, cores 8-15, game2, dead online server - as room.ps1. Writes E:\SvR2011 Work\hctp\tmp\played.json.
param([Parameter(Mandatory = $true)][string]$Name, [string]$Row = "HCTP BACKSTAGE", [double]$ShotEvery = 5, [int]$Shots = 1500, [switch]$Easy, [string[]]$Mods = @("hctpworld", "hctpfountain", "hctp36"), [switch]$NoMusic, [string]$Set = "mods_b43", [string]$Shared = "", [string[]]$First = @(), [string[]]$Before = @(), [string]$Env = "", [string]$Menu = "ONE ON ONE", [string]$Until = "", [string[]]$GameArg = @(), [switch]$VsShot,
      [string]$Exe = $(throw "name the build: -Exe <folder>\svr2011_dbg.exe (no default: an old one was tested unnoticed)"))
$ErrorActionPreference = "Stop"
if (($GameArg -join " ") -match "resolution_scale=[2-9]") { $ShotEvery = 0 }   # (12 MB a picture: 25 Dec, two matches put 16 GB on D:; only the script's own shots)
$work = "E:\SvR2011 Work\hctp"
$main = "D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\port"
$game2 = Join-Path $main "runs\svrtest\game2"
if (Test-Path "$work\FROZEN.flag") { throw "FROZEN.flag" }
. (Join-Path $PSScriptRoot "light_start.ps1")
Wait-DiskCalm
$svrtest = Get-LightSvrtest $main $work
# (the shared lock first, before anything in game2 is changed: 25 Dec, two starts in the same second)
. (Join-Path $PSScriptRoot "game_lock.ps1")
$lockToken = Enter-GameLock "hctp $Name"
trap { Exit-GameLock $lockToken; break }
$busy = @(Get-CimInstance Win32_Process | Where-Object { ([string]$_.ExecutablePath).StartsWith("$game2\", [StringComparison]::OrdinalIgnoreCase) })
if ($busy) { throw "game2 is in use: PID $($busy[0].ProcessId)" }
Get-ChildItem Env: | Where-Object { $_.Name -like "SVR2011_*" } | ForEach-Object { [Environment]::SetEnvironmentVariable($_.Name, $null, "Process") }
$toml = Join-Path $game2 "svr2011.toml"
. (Join-Path $main "tools\test_guard.ps1")
$t = [IO.File]::ReadAllText($toml)
if ($t -notmatch '(?m)^\s*online_server\s*=') { [IO.File]::WriteAllText($toml, "online_server = `"$SvrDeadServer`"`r`n" + $t) }
$env:SVR2011_AFFINITY = $(if (Get-Process ninja, cl, link, lld-link, clang-cl, 'clang++', clang -ErrorAction SilentlyContinue) { "0F00" } else { "FF00" })  # (Main, 24 Dec: 8-11 while something compiles)
if ($env:HCTP_ROOMS_OFF) { Remove-Item Env:SVR2011_TEST_BACKSTAGE_MODS -ErrorAction SilentlyContinue } else { $env:SVR2011_TEST_BACKSTAGE_MODS = "1" }   # (backstage mods load at all; no ROW, RULE or MATCH: the menus choose)
$env:HCTP_KIT_SHARED = $(if ($Shared) { "$work\$Shared" } else { "" }); $env:HCTP_KIT_SKIP = $(if ($NoMusic) { "_hctp_music" } else { "" })
$ulog = Join-Path $work "runs\$Name.hctp_updates.log"
$env:SVR2011_TEST_HCTP_LOG = $ulog
if (-not $Until) { $Until = if ($Menu -eq "ONE ON ONE") { "match: rule 1B" } else { "match: rule 7" } }
$steps = Join-Path $work "tmp\played_steps.txt"
# (the pause after the row: the select screen takes A only once it is open)
foreach ($kv in ($Env -split ';' | Where-Object { $_ -match '=' })) { $w = $kv -split '=', 2; [Environment]::SetEnvironmentVariable($w[0].Trim(), $w[1].Replace('%3B', ';'), "Process") }
[IO.File]::WriteAllText($steps, (($Before | ForEach-Object { "$_`n" }) -join "") + "route main`nmenu PLAY`nmenu $Menu`n$(if ($env:HCTP_RING) { "menu $($env:HCTP_RING)`n" } else { "menu BACKSTAGE`n$(if ($env:HCTP_MENU2) { "menu $($env:HCTP_MENU2)`n$(if ($env:HCTP_MENU_SHOT) { "wait 1800`nshot menu_rows`n" })" })menu $Row`n" })$(if ($VsShot) { "pressuntil A VS screen: theme`nwait 900`nshot vs1`nwait 900`nshot vs2`nwait 900`nshot vs3`n" })pressuntil A $Until`nuntil replay recorder recording`n" + (($First | ForEach-Object { "$_`n" }) -join ""))
if ($env:HCTP_STEPS) { [IO.File]::WriteAllText($steps, $env:HCTP_STEPS) }   # (own steps only: the menus are driven by hand through the run's input.txt)
$inv = [Globalization.CultureInfo]::InvariantCulture
$noMods = "$Mods" -eq "none"   # (-Mods none: no room mods at all, for a comparison with an exe without HCTP)
$modList = ($Mods | ForEach-Object { if ($noMods) { "none" } elseif ([IO.Path]::IsPathRooted($_)) { $_ } else { Join-Path $work "$Set\$_" } }) -join ','
$keep = if (-not $noMods -and (Test-SameMods $game2 ($modList -split ',') $Exe $work)) { " --keep-mods" } else { "" }
Write-Host "mods: $(if ($keep) { 'kept, nothing copied' } else { 'copied' })"
$job = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\tmp\played_svrtest.txt" -RedirectStandardError "$work\tmp\played_svrtest.err" -ArgumentList (
    "-NoProfile -ExecutionPolicy Bypass -File `"$svrtest`" script `"$steps`" --exe `"$Exe`" --slot 2 --mods `"$modList`"$keep --userdata `"$work\$(if ($env:HCTP_UD) { $env:HCTP_UD } elseif ($Easy) { "ud_easy" } else { "ud" })`" --name $Name --wait 300 --keep " +
    "--arg --resolution_scale=1 --arg --window_width=640 --arg --window_height=400" +
    $(if ($ShotEvery -gt 0) { " --arg --dbg_shot=every:$($ShotEvery.ToString($inv)):$Shots" }) +
    $(if ($Easy) { " --arg --cpu_reversal_chance=0 --arg --cpu_damage_level=0 --arg --cpu_ai_pins=0 --arg --cpu_ai_weapons=0" }) +
    (($GameArg | ForEach-Object { " --arg $_" }) -join ""))
# (the shared music: no manifest, so put beside the rooms once svrtest refreshed Mods and started the game)
$until = (Get-Date).AddSeconds(900); $g = $null
while (-not $g -and (Get-Date) -lt $until -and -not $job.HasExited) {
    Start-Sleep -Milliseconds 500
    $g = Get-CimInstance Win32_Process -Filter "Name = 'svr2011_dbg.exe'" | Where-Object { $_.CommandLine -like "*_$Name\*" } | Select-Object -First 1
}
if (-not $g) { Get-Content "$work\tmp\played_svrtest.txt", "$work\tmp\played_svrtest.err"; throw "no game" }
Set-GameLockPid $lockToken $g.ProcessId; Watch-GameLock $lockToken $g.ProcessId; $lockToken = ""   # (the lock is the game's now and goes when it ends)
if (-not $noMods) { Sync-Shared "$work\$(if ($Shared) { $Shared } else { $Set })" $game2 $(if ($NoMusic) { "_hctp_music" } else { @() }) }
$run = (Get-ChildItem "$main\runs\svrtest" -Directory -Filter "*_$Name" | Select-Object -Last 1).FullName
@{ pid = [int]$g.ProcessId; run = $run; ulog = $ulog; row = $Row; name = $Name } | ConvertTo-Json | Set-Content "$work\tmp\played.json" -Encoding ASCII
$job.WaitForExit(330000) | Out-Null
Select-String -Path "$run\game.log" -Pattern "match: rule 1B|backstage area '|replay recorder recording|menu select" | ForEach-Object { $_.Line.Substring(12, [Math]::Min(150, $_.Line.Length - 12)) }
Get-Content "$work\tmp\played.json"
