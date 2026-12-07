# EDIT BRANDS hidden runs (game2, muted, scripted pad 1 only), on the months-in save's copy. Summary: the run's log lines.
param([string[]]$Only = @())
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud"
$proof = "$kit\proof\brands"
New-Item -ItemType Directory -Force $proof | Out-Null
$summary = "$proof\summary.txt"
Set-Content $summary -Value "EDIT BRANDS runs" -Encoding utf8
function Run([string]$name, [string[]]$route, [string[]]$expect, [string[]]$absent = @(), [string]$at = "", [switch]$Keep) {
    if ($Only.Count -and $Only -notcontains $name) { return }
    if (-not $Keep) { robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null }
    $env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"; $env:SVR2011_TEST_EDIT_GOTO = "brands"; $env:SVR2011_TEST_BRAND_AT = $at
    $file = "$kit\brt_$name.txt"; Set-Content $file -Value $route -Encoding ascii
    $a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "brt$name", "--wait", "600", "--quit", "6s", "--slot", "2", "--arg", "--extra_universe=true")
    & $svr @a *> "$kit\brt_$name.run.txt"
    $m = Select-String -Path "$kit\brt_$name.run.txt" -Pattern '"folder":\s+"(.+)"'
    $d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
    Add-Content $summary "`n==== $name" -Encoding utf8
    $ok = $false
    if ($d -and (Test-Path "$d\game.log")) {
        Copy-Item "$d\game.log" "$proof\$name.log"
        Select-String -Path "$d\game.log" -Pattern "EDIT BRANDS|crash|Saving content|saved - kept|script input: (all steps|until)" | ForEach-Object { $l = $_.Line; $i = $l.IndexOf('] [t'); $t = $l.Substring(11, 13) + $l.Substring($i + 9); if ($t.Length -gt 230) { $t.Substring(0, 230) } else { $t } } | Add-Content $summary -Encoding utf8
        $text = Get-Content "$d\game.log" -Raw
        $ok = $true
        foreach ($e in $expect) { if ($text -notmatch $e) { $ok = $false; Add-Content $summary "MISSING: $e" -Encoding utf8 } }
        foreach ($e in $absent) { if ($text -match $e) { $ok = $false; Add-Content $summary "PRESENT (should not be): $e" -Encoding utf8 } }
        if ($text -notmatch "script input: all steps done") { $ok = $false; Add-Content $summary "MISSING: the route's end" -Encoding utf8 }
        if ($text -match "crash:") { $ok = $false; Add-Content $summary "CRASH" -Encoding utf8 }
        Remove-Item $d -Recurse -Force
    } else { Add-Content $summary "NO RUN FOLDER" -Encoding utf8 }
    Add-Content $summary ("result: " + $(if ($ok) { "as expected" } else { "OFF PLAN" })) -Encoding utf8
    Remove-Item $file, "$kit\brt_$name.run.txt" -Force -ErrorAction SilentlyContinue
}
$open = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 300", "wait 3000", "press A 300", "wait 3000")  # (48 C: the brands' cards, then A on the card)
function Sim($n) { $r = @(); 0..($n - 1) | ForEach-Object { $r += @("press X 300", "wait 5000"); if ($_ -lt $n - 1) { $r += @("press DOWN", "wait 1500") } }; $r += @("press X 300", "wait 4000", "press LEFT", "wait 1500", "press A 300", "wait 30000", "where"); return $r }
# 1. Jericho (104, RAW) moved on - to SmackDown; his partner asked about (A: him too)
Run "partner_yes" ($open + @("press A 300", "wait 3000", "press A 300", "wait 3000", "where")) @("EDIT BRANDS opened", "CHRIS JERICHO \(104\) brand 0 -> 1", "104's team partners moved too", "\(218\) brand \d -> 1") @() "104"
# 2. the same, B: only Jericho
Run "partner_no" ($open + @("press A 300", "wait 3000", "press B 300", "wait 3000", "where")) @("CHRIS JERICHO \(104\) brand 0 -> 1", "104's team partners left") @("\(218\) brand \d -> 1") "104"
# 3. a champion (131, CM Punk, World Heavyweight - SmackDown) to the free agents: refused
Run "champion" ($open + @("press A 300", "wait 3000", "where")) @("\(131\) holds title \d+: not to ECW") @("\(131\) brand 1 -> 2") "131"
# 4. ADD SUPERSTAR to RAW: the first two of the others marked, START
Run "add" ($open + @("press X 300", "wait 2000", "press A 300", "wait 800", "press DOWN", "wait 800", "press A 300", "wait 800", "press START 300", "wait 3000", "where")) @("ADD SUPERSTAR to RAW: 2 moved, 0 refused")
# 5. Jericho moved, RAW's night simulated (the game saves); the next start: Jericho on SmackDown
Run "saved" ($open + @("press A 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press A 300", "wait 3000", "press B 300", "wait 3000", "press UP", "wait 1500", "press UP", "wait 1500", "press UP", "wait 1500", "press UP", "wait 1500", "press UP", "wait 1500", "press UP", "wait 1500", "press UP", "wait 1500", "press A 300", "wait 6000") + (Sim 5) + @("wait 2000", "press B 300", "wait 8000", "where")) @("CHRIS JERICHO \(104\) brand 0 -> 1", "superstar mods: the save written") @() "104"
Run "saved_next" ($open + @("wait 3000", "where")) @("EDIT BRANDS opened - .*, 104 1") @() "" -Keep

# 6. Jericho moved, the page left (B): the hub's own save at once, the hub stays; the next start: Jericho on SmackDown
Run "leave_save" ($open + @("press A 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press A 300", "wait 15000", "where")) @("EDIT BRANDS left after changes - the hub's save started", "EDIT BRANDS' save written - the hub stays", "superstar mods: the save written") @("leaving the hub") "104"
Run "leave_save_next" ($open + @("wait 3000", "where")) @("EDIT BRANDS opened - .*, 104 1") @() "" -Keep
# 7. the page left with no change: no save
Run "leave_nochange" ($open + @("press B 300", "wait 3000", "press B 300", "wait 10000", "where")) @("EDIT BRANDS opened") @("EDIT BRANDS left after changes", "the save written")
# 48 C: BACK after a move, NO: the move undone, no save
Run "back_no" ($open + @("press A 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 6000", "where")) @("CHRIS JERICHO \(104\) brand 0 -> 1", "BACK after moves: asked to save", "moves undone, not saved", "CHRIS JERICHO \(104\) brand 1 -> 0") @("the hub's save started") "104"
# 48 C: SAVE CHANGES after a move: saved, left
Run "save_row" ($open + @("press A 300", "wait 3000", "press B 300", "wait 3000", "press B 300", "wait 3000", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 800", "press A 300", "wait 15000", "where")) @("EDIT BRANDS left after changes - the hub's save started", "EDIT BRANDS' save written - the hub stays") @("asked to save") "104"

# 49 (third brand): Kofi Kingston (176, SmackDown) moved on with A - to ECW
Run "ecw_move" ($open + @("press A 300", "wait 3000", "where")) @("KOFI KINGSTON \(176\) brand 1 -> 2") @() "176"
# 49: ECW's show off (the card's LEFT), SAVE CHANGES: written
Run "ecw_show" ($open + @("press B 300", "wait 3000", "press DOWN", "wait 800", "press DOWN", "wait 800", "press LEFT", "wait 1000", "press DOWN", "wait 800", "press DOWN", "wait 800", "press A 300", "wait 8000", "where")) @("the third brand's show - off \(written by the editor\)")
