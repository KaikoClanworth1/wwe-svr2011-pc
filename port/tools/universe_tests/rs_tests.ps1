# RESET UNIVERSE hidden runs (game2, muted, scripted pad 1 only), on the months-in save's copy (day 168) with a few set-up
# files of ours added (what a player's EDIT UNIVERSE leaves). Summary: the run's log lines, the files before and after,
# the marker, the save file's day.
param([string[]]$Only = @())
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud"
$proof = "$kit\proof\reset"
New-Item -ItemType Directory -Force $proof | Out-Null
$summary = "$proof\summary.txt"
Set-Content $summary -Value "RESET UNIVERSE runs" -Encoding utf8
function Fresh {
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    Remove-Item "$ud\Backups" -Recurse -Force -ErrorAction SilentlyContinue
    Set-Content "$ud\Saves\.universe\extra_plan.txt" -Value @("tue=superstars") -Encoding ascii
    Set-Content "$ud\Saves\.universe\extra_matches.txt" -Value @("raw=pay-per-view,game,6") -Encoding ascii
    Set-Content "$ud\Saves\.universe\extra_titles.txt" -Value @("raw=WWE,UNIFIED_TAG,MILLION,DIVAS") -Encoding ascii
    Set-Content "$ud\Saves\.universe\extra_divisions.txt" -Value @("division:Cruiser Club|raw|5|0|1|218,175,272") -Encoding ascii
}
function State { return "files: " + ((Get-ChildItem "$ud\Saves\.universe" -File | Where-Object { $_.Name -like "extra*" } | ForEach-Object { $_.Name }) -join ",") + "; marker " + (Test-Path "$ud\Saves\.universe\extra_reset_pending.txt") + "; save " + ((python "$PSScriptRoot\udump.py" "$ud\Saves\SaveData.dat" | Select-String "^day") -join " ") + "; backups: " + ((Get-ChildItem "$ud\Backups" -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName.Substring($ud.Length + 1) }) -join ", ") }
function Run([string]$name, [string[]]$route, [string[]]$expect, [string[]]$absent = @(), [switch]$Keep) {
    if ($Only.Count -and $Only -notcontains $name) { return }
    if (-not $Keep) { Fresh }
    Add-Content $summary "`n==== $name`nbefore - $(State)" -Encoding utf8
    $env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"; $env:SVR2011_TEST_EDIT_GOTO = "reset"
    $file = "$kit\rs_$name.txt"; Set-Content $file -Value $route -Encoding ascii
    $a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "rs$name", "--wait", "420", "--quit", "6s", "--slot", "2", "--arg", "--extra_universe=true")
    if ($name -eq "saved") { $a += @("--arg", "--dbg_from=start", "--arg", "--dbg_shot=every:4:75") }
    & $svr @a *> "$kit\rs_$name.run.txt"
    $m = Select-String -Path "$kit\rs_$name.run.txt" -Pattern '"folder":\s+"(.+)"'
    $d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
    $ok = $false
    if ($d -and (Test-Path "$d\game.log")) {
        Copy-Item "$d\game.log" "$proof\$name.log"
        if (Test-Path "$d\shot_*.png") { New-Item -ItemType Directory -Force "$proof\$name" | Out-Null; Copy-Item "$d\shot_*.png" "$proof\$name\" }
        Select-String -Path "$d\game.log" -Pattern "RESET|title holders|title \d+ holders|save loaded|changed - day|crash|script input: (all steps|until)" | ForEach-Object { $l = $_.Line; $i = $l.IndexOf('] [t'); $t = $l.Substring(11, 13) + $l.Substring($i + 9); if ($t.Length -gt 240) { $t.Substring(0, 240) } else { $t } } | Add-Content $summary -Encoding utf8
        $text = Get-Content "$d\game.log" -Raw
        $ok = $true
        foreach ($e in $expect) { if ($text -notmatch $e) { $ok = $false; Add-Content $summary "MISSING: $e" -Encoding utf8 } }
        foreach ($e in $absent) { if ($text -match $e) { $ok = $false; Add-Content $summary "PRESENT (should not be): $e" -Encoding utf8 } }
        if ($text -notmatch "script input: all steps done") { $ok = $false; Add-Content $summary "MISSING: the route's end" -Encoding utf8 }
        if ($text -match "crash:") { $ok = $false; Add-Content $summary "CRASH" -Encoding utf8 }
        Remove-Item $d -Recurse -Force
    } else { Add-Content $summary "NO RUN FOLDER" -Encoding utf8 }
    Add-Content $summary "after - $(State)" -Encoding utf8
    Add-Content $summary ("result: " + $(if ($ok) { "as expected" } else { "OFF PLAN" })) -Encoding utf8
    Remove-Item $file, "$kit\rs_$name.run.txt" -Force -ErrorAction SilentlyContinue
}
$to_reset = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000")
$reset = $to_reset + @("press A 300", "wait 3000", "where", "press A 300", "wait 5000", "where", "press A 300", "wait 15000", "where")
function Sim($n) { $r = @(); 0..($n - 1) | ForEach-Object { $r += @("press X 300", "wait 5000"); if ($_ -lt $n - 1) { $r += @("press DOWN", "wait 1500") } }; $r += @("press X 300", "wait 4000", "press LEFT", "wait 1500", "press A 300", "wait 30000", "where"); return $r }
$saveSteps = @("wait 2000", "press B 300", "wait 3000", "press B 300", "wait 5000", "press LEFT", "wait 2500", "press A 300", "wait 14000", "press A 300", "wait 8000", "where")
# the reset saved at once: A on the result page leaves the hub (its B) - the game's own save, as after a night
Run "savenow" ($reset + @("press A 300", "wait 25000", "where")) @("stock teams back \(0 put back\), relationships back, the game's save asked for", "RESET UNIVERSE saved - kept", "RESET UNIVERSE's save written - leaving the hub") @()
Run "savenow_next" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where") @("save loaded - day 84") @("set-up back") -Keep
# 1. cancel at the last warning: nothing changes, no backup
Run "cancel" ($to_reset + @("press A 300", "wait 3000", "press A 300", "wait 3000", "press B 300", "wait 3000", "where")) @("RESET UNIVERSE - the last warning", "RESET UNIVERSE cancelled") @("RESET UNIVERSE done")
# 2. reset, the game closed on the result page (not saved): the set-up files in the backup, the marker; a start - the set-up back
Run "nosave" $reset @("RESET UNIVERSE - the last warning", "RESET UNIVERSE done \(BACKUP: \d{8}-\d{6}\)", "backup .+ \(4 set-up files in it\)", "title 1 holders 123/512")
Run "nosave_next" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where") @("RESET UNIVERSE was never saved - the set-up back from .+ \(4 files\)") @() -Keep