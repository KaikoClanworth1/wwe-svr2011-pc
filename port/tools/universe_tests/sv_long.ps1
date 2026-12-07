# Survivor Series 3-on-3 LONG hidden runs (game, slot 1, muted, scripted pad 1). The months-in save's copy with its day set to 305
# (SVR2011_TEST_UNIVERSE_DAY): SmackDown simulated, the game moves on to day 307 and books Survivor Series.
param([string[]]$Only = @())
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud1"
$proof = "$kit\proof\survivor_long"
New-Item -ItemType Directory -Force $proof | Out-Null
$summary = "$proof\summary.txt"
Set-Content $summary -Value "Survivor Series long runs" -Encoding utf8
function Sim($n) { $r = @(); 0..($n - 1) | ForEach-Object { $r += @("press X 300", "wait 5000"); if ($_ -lt $n - 1) { $r += @("press DOWN", "wait 1500") } }; $r += @("press X 300", "wait 4000", "press LEFT", "wait 1500", "press A 300", "wait 30000", "where"); return $r }
function Run([string]$name, [string[]]$route, [string[]]$expect, [string[]]$absent = @(), [bool]$extra = $true, [string[]]$matches = @(), [string]$shots = "") {
    if ($Only.Count -and $Only -notcontains $name) { return }
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($matches) { Set-Content "$ud\Saves\.universe\extra_matches.txt" -Value $matches -Encoding ascii }
    $env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"; $env:SVR2011_TEST_UNIVERSE_DAY = $null; $env:SVR2011_TEST_LOSE = "1,40"
    $file = "$kit\svl_$name.txt"; Set-Content $file -Value $route -Encoding ascii
    $a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "svl$name", "--wait", "7000", "--quit", "6s", "--slot", "1")
    if ($extra) { $a += @("--arg", "--extra_universe=true") }
    if ($shots) { $a += @("--arg", "--dbg_from=start", "--arg", "--dbg_shot=$shots") }
    & $svr @a *> "$kit\svl_$name.run.txt"
    $m = Select-String -Path "$kit\svl_$name.run.txt" -Pattern '"folder":\s+"(.+)"'
    $d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
    Add-Content $summary "`n==== $name" -Encoding utf8
    $ok = $false
    if ($d -and (Test-Path "$d\game.log")) {
        Copy-Item "$d\game.log" "$proof\$name.log"
        if ($shots) { New-Item -ItemType Directory -Force "$proof\$name" | Out-Null; Copy-Item "$d\shot_*.png" "$proof\$name\" -ErrorAction SilentlyContinue }
        Select-String -Path "$d\game.log" -Pattern "Survivor Series|day \d+ set to|changed - day|added PPV|match: rule|match: person|crash" | ForEach-Object { $l = $_.Line; $i = $l.IndexOf('] [t'); $t = $l.Substring(11, 13) + $l.Substring($i + 9); if ($t.Length -gt 260) { $t.Substring(0, 260) } else { $t } } | Add-Content $summary -Encoding utf8
        $text = Get-Content "$d\game.log" -Raw
        $ok = $true
        foreach ($e in $expect) { if ($text -notmatch $e) { $ok = $false; Add-Content $summary "MISSING: $e" -Encoding utf8 } }
        foreach ($e in $absent) { if ($text -match $e) { $ok = $false; Add-Content $summary "PRESENT (should not be): $e" -Encoding utf8 } }
        if ($text -notmatch "script input: all steps done") { $ok = $false; Add-Content $summary "MISSING: the route's end" -Encoding utf8 }
        if ($text -match "crash:") { $ok = $false; Add-Content $summary "CRASH" -Encoding utf8 }
        Remove-Item $d -Recurse -Force
    } else { Add-Content $summary "NO RUN FOLDER" -Encoding utf8 }
    Add-Content $summary ("result: " + $(if ($ok) { "as expected" } else { "OFF PLAN" })) -Encoding utf8
    Remove-Item $file, "$kit\svl_$name.run.txt" -Force -ErrorAction SilentlyContinue
}
# The months-in save (day 168, month 6) to Survivor Series (day 307, month 10): every show simulated - a week RAW,
# Superstars, SmackDown; a month four weeks and its pay-per-view - then month 10's four weeks; on day 307 the card.
$cal = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 6000")
foreach ($m in 6..9) { 1..4 | ForEach-Object { $cal += (Sim 4) + (Sim 3) + (Sim 4) }; $cal += (Sim 6) }
1..4 | ForEach-Object { $cal += (Sim 4) + (Sim 3) + (Sim 4) }
$cal += @("wait 6000", "where")
# 1. simulated: the 3-on-3 booked, the night simulated, the next day
Run "long_simulated" ($cal + (Sim 7) + @("wait 6000", "where")) @("changed - day 307", "Survivor Series day 307 - a 3-on-3 elimination \(rule 0B\)", "added PPV #0: rule 11 title 255 people 6 state 2", "changed - day 308") @() $true @() "every:60:200"
# 2. played: the 3-on-3 started from the list (its sixth row, before the main event)
Run "long_played" ($cal + @("press DOWN", "wait 1200", "press DOWN", "wait 1200", "press DOWN", "wait 1200", "press DOWN", "wait 1200", "press DOWN", "wait 1500", "pressuntil A match: rule", "wait 60000", "where")) @("Survivor Series day 307 - a 3-on-3 elimination", "match: rule 0B") @() $true @() "every:60:200"
