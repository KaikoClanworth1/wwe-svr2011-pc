# EDIT SHOW (the drafts) hidden runs (game2, muted, scripted pad 1 only), on the months-in save's copy. Summary: the run's log lines.
param([string[]]$Only = @())
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud"
$proof = "$kit\proof\showpage"
New-Item -ItemType Directory -Force $proof | Out-Null
$summary = "$proof\summary.txt"
Set-Content $summary -Value "EDIT SHOW runs" -Encoding utf8
function Run([string]$name, [string[]]$route, [string[]]$expect, [string[]]$absent = @(), [string]$at = "", [switch]$Keep, [string]$goto = "shows") {
    if ($Only.Count -and $Only -notcontains $name) { return }
    if (-not $Keep) { robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null }
    $env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"; $env:SVR2011_TEST_EDIT_GOTO = $goto; $env:SVR2011_TEST_BRAND_AT = $at
    $file = "$kit\sht_$name.txt"; Set-Content $file -Value $route -Encoding ascii
    $a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "sht$name", "--wait", "600", "--quit", "6s", "--slot", "2", "--arg", "--extra_universe=true")
    & $svr @a *> "$kit\sht_$name.run.txt"
    $m = Select-String -Path "$kit\sht_$name.run.txt" -Pattern '"folder":\s+"(.+)"'
    $d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
    Add-Content $summary "`n==== $name" -Encoding utf8
    $ok = $false
    if ($d -and (Test-Path "$d\game.log")) {
        Copy-Item "$d\game.log" "$proof\$name.log"
        Select-String -Path "$d\game.log" -Pattern "EDIT SHOW|EDIT CHAMPIONSHIPS|EDIT CUTSCENES|universe edit: questions|crash|Saving content|saved - kept|script input: (all steps|until)" | ForEach-Object { $l = $_.Line; $i = $l.IndexOf('] [t'); $t = $l.Substring(11, 13) + $l.Substring($i + 9); if ($t.Length -gt 230) { $t.Substring(0, 230) } else { $t } } | Add-Content $summary -Encoding utf8
        $text = Get-Content "$d\game.log" -Raw
        $ok = $true
        foreach ($e in $expect) { if ($text -notmatch $e) { $ok = $false; Add-Content $summary "MISSING: $e" -Encoding utf8 } }
        foreach ($e in $absent) { if ($text -match $e) { $ok = $false; Add-Content $summary "PRESENT (should not be): $e" -Encoding utf8 } }
        if ($text -notmatch "script input: all steps done") { $ok = $false; Add-Content $summary "MISSING: the route's end" -Encoding utf8 }
        if ($text -match "crash:") { $ok = $false; Add-Content $summary "CRASH" -Encoding utf8 }
        Remove-Item $d -Recurse -Force
    } else { Add-Content $summary "NO RUN FOLDER" -Encoding utf8 }
    Add-Content $summary ("result: " + $(if ($ok) { "as expected" } else { "OFF PLAN" })) -Encoding utf8
    Remove-Item $file, "$kit\sht_$name.run.txt" -Force -ErrorAction SilentlyContinue
}
# RAW's page (a stock show: rows -1 CHAMPIONSHIPS, 0 TITLE MATCHES .. 3 CUTSCENES, 4 SAVE CHANGES, 5 CANCEL)
$open = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 300", "wait 4000", "press A 300", "wait 5000")
$change = @("press RIGHT", "wait 1500")
$toSave = @("press DOWN", "wait 900", "press DOWN", "wait 900", "press DOWN", "wait 900", "press DOWN", "wait 1500")
# 1. a change, SAVE CHANGES: written
Run "save" ($open + $change + $toSave + @("press A 300", "wait 4000", "where")) @("EDIT SHOW drawn as the draft", "EDIT SHOWS - raw left \(written\)") @("asked to save")
# 2. a change, CANCEL: not written, no question
Run "cancel" ($open + $change + $toSave + @("press DOWN", "wait 1500", "press A 300", "wait 4000", "where")) @("EDIT SHOWS - raw left \(NOT written - cancelled\)") @("asked to save", "left \(written\)")
# 3. a change, B, A (yes): asked, written
Run "ask_yes" ($open + $change + @("press B 300", "wait 4000", "press A 300", "wait 4000", "where")) @("B with changes: asked to save", "questions drawn as the game's team menu \(page 12\)", "EDIT SHOWS - raw left \(written\)")
# 4. a change, B, B (no): asked, not written
Run "ask_no" ($open + $change + @("press B 300", "wait 4000", "press B 300", "wait 4000", "where")) @("B with changes: asked to save", "EDIT SHOWS - raw left \(NOT written - cancelled\)") @("left \(written\)")
# 5. no change, B: left, no question
Run "plain_b" ($open + @("press B 300", "wait 4000", "where")) @("EDIT SHOWS - raw left \(no change\)") @("asked to save")
# 6. the CHAMPIONSHIPS row: LEFT / RIGHT changes nothing written
Run "champ_row" ($open + @("press UP", "wait 900", "press RIGHT", "wait 900", "press RIGHT", "wait 1500", "press B 300", "wait 4000", "where")) @("EDIT SHOWS - raw left \(no change\)") @("asked to save")
# ---- B, EDIT CHAMPIONSHIPS (rows 0-7 the slots, 8 DIVISIONS, 9 RANKINGS, 10 TAG TEAMS, 11 SAVE CHANGES, 12 CANCEL)
$belts = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 300", "wait 5000")
$toBeltSave = @(); 1..11 | ForEach-Object { $toBeltSave += @("press DOWN", "wait 700") }; $toBeltSave += @("wait 1000")
# 7. a change, SAVE CHANGES: written
Run "belt_save" ($belts + @("press RIGHT", "wait 1500") + $toBeltSave + @("press A 300", "wait 4000", "where")) @("EDIT CHAMPIONSHIPS left \(the belts written\)") @("asked to save") -goto championships
# 8. a change, B, B (no): asked, not written
Run "belt_ask_no" ($belts + @("press RIGHT", "wait 1500", "press B 300", "wait 4000", "press B 300", "wait 4000", "where")) @("EDIT CHAMPIONSHIPS - B with changes: asked to save", "EDIT CHAMPIONSHIPS left \(NOT written - cancelled\)") @("the belts written") -goto championships
# 9. from EDIT SHOW: A on CHAMPIONSHIPS opens RAW's place, B back to the show's page, B leaves it
Run "from_show" ($open + @("press UP", "wait 900", "press A 300", "wait 4000", "press B 300", "wait 4000", "press B 300", "wait 4000", "where")) @("EDIT CHAMPIONSHIPS from the show's page \(slot 0\)", "EDIT CHAMPIONSHIPS left \(no change\)", "EDIT SHOWS - raw left \(no change\)")
# ---- E, EDIT CUTSCENES (from EDIT SCHEDULE's row, three down)
$cuts = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press DOWN", "wait 1200", "press DOWN", "wait 1200", "press DOWN", "wait 2500", "press A 300", "wait 5000")
# 10. RAW off, B: written once
Run "cuts_raw" ($cuts + @("press RIGHT", "wait 1500", "press B 300", "wait 4000", "where")) @("EDIT CUTSCENES chosen", "EDIT CUTSCENES - raw cutscenes off", "EDIT CUTSCENES left \(1 written\)") -goto schedule
# 11. no change, B: nothing written
Run "cuts_none" ($cuts + @("press B 300", "wait 4000", "where")) @("EDIT CUTSCENES left \(0 written\)") @("cutscenes off") -goto schedule

