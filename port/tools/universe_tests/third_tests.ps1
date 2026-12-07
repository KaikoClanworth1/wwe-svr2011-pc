# Third brand (ECW) hidden runs (game2, muted, scripted pad 1). The months-in save's copy with its day set to 305
# (SVR2011_TEST_UNIVERSE_DAY): SmackDown simulated, the game moves on to day 307 and books Survivor Series.
param([string[]]$Only = @())
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud1"
$proof = "$kit\proof\third"
New-Item -ItemType Directory -Force $proof | Out-Null
$summary = "$proof\summary.txt"
Set-Content $summary -Value "Third brand runs" -Encoding utf8
function Sim($n) { $r = @(); 0..($n - 1) | ForEach-Object { $r += @("press X 300", "wait 5000"); if ($_ -lt $n - 1) { $r += @("press DOWN", "wait 1500") } }; $r += @("press X 300", "wait 4000", "press LEFT", "wait 1500", "press A 300", "wait 30000", "where"); return $r }
function Run([string]$name, [string[]]$route, [string[]]$expect, [string[]]$absent = @(), [bool]$extra = $true, [string[]]$matches = @(), [string]$shots = "", [string]$set = "", [string[]]$plan = @(), [string[]]$brands = @(), [string]$goto = "") {
    if ($Only.Count -and $Only -notcontains $name) { return }
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($matches) { Set-Content "$ud\Saves\.universe\extra_matches.txt" -Value $matches -Encoding ascii }
    if ($plan) { Set-Content "$ud\Saves\.universe\extra_plan.txt" -Value $plan -Encoding ascii }
    if ($brands) { Set-Content "$ud\Saves\.universe\extra_brands.txt" -Value $brands -Encoding ascii }
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    $env:SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp"; $env:SVR2011_TEST_EDIT_GOTO = $(if ($goto) { $goto } else { $null })
    $env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"; $env:SVR2011_TEST_UNIVERSE_DAY = $script:day; $env:SVR2011_TEST_SET_BRAND = $set; $env:SVR2011_TEST_LOSE = "1,40"
    $file = "$kit\tbt_$name.txt"; Set-Content $file -Value $route -Encoding ascii
    $a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "tbt$name", "--wait", "700", "--quit", "6s", "--slot", "1")
    if ($extra) { $a += @("--arg", "--extra_universe=true") }
    if ($shots) { $a += @("--arg", "--dbg_from=start", "--arg", "--dbg_shot=$shots") }
    & $svr @a *> "$kit\tbt_$name.run.txt"
    $m = Select-String -Path "$kit\tbt_$name.run.txt" -Pattern '"folder":\s+"(.+)"'
    $d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
    Add-Content $summary "`n==== $name" -Encoding utf8
    $ok = $false
    if ($d -and (Test-Path "$d\game.log")) {
        Copy-Item "$d\game.log" "$proof\$name.log"
        if ($shots) { New-Item -ItemType Directory -Force "$proof\$name" | Out-Null; Copy-Item "$d\shot_*.png" "$proof\$name\" -ErrorAction SilentlyContinue }
        Select-String -Path "$d\game.log" -Pattern "third brand|brand of \d+ set|cutscenes off|custom brand|its own brand|released|changed - day|crash" | ForEach-Object { $l = $_.Line; $i = $l.IndexOf('] [t'); $t = $l.Substring(11, 13) + $l.Substring($i + 9); if ($t.Length -gt 260) { $t.Substring(0, 260) } else { $t } } | Add-Content $summary -Encoding utf8
        $text = Get-Content "$d\game.log" -Raw
        $ok = $true
        foreach ($e in $expect) { if ($text -notmatch $e) { $ok = $false; Add-Content $summary "MISSING: $e" -Encoding utf8 } }
        foreach ($e in $absent) { if ($text -match $e) { $ok = $false; Add-Content $summary "PRESENT (should not be): $e" -Encoding utf8 } }
        if ($text -notmatch "script input: all steps done") { $ok = $false; Add-Content $summary "MISSING: the route's end" -Encoding utf8 }
        if ($text -match "crash:") { $ok = $false; Add-Content $summary "CRASH" -Encoding utf8 }
        Remove-Item $d -Recurse -Force
    } else { Add-Content $summary "NO RUN FOLDER" -Encoding utf8 }
    Add-Content $summary ("result: " + $(if ($ok) { "as expected" } else { "OFF PLAN" })) -Encoding utf8
    Remove-Item $file, "$kit\tbt_$name.run.txt" -Force -ErrorAction SilentlyContinue
}
$script:day = $null
$ten = "110:2,145:2,279:2,102:2,176:2,125:2,276:2,160:2,56:2,297:2"
$week0 = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 6000") + (Sim 4) + @("wait 4000", "where") + (Sim 3) + @("wait 4000", "where")
# 1. ten on ECW, its show the Superstars show (the default): the night re-cast and simulated
Run "recast" $week0 @("the third brand's night \(superstars day 171\) - 3 of 3 matches re-cast with its 10 members", "result writer: show type 4, week 0, match 2") @("8 needed") $true @() "" $ten
# 2. five on ECW: the game's card stays
Run "few" $week0 @("the third brand's night \(superstars day 171\) - 5 members, 8 needed: the game's card stays", "result writer: show type 4, week 0, match 2") @("matches re-cast") $true @() "" "110:2,145:2,279:2,102:2,176:2"
# 3. ECW's show off: nothing re-cast
Run "show_off" $week0 @("result writer: show type 4, week 0, match 2") @("the third brand's night") $true @("third-brand=off") "" $ten
# 4. Extra Universe off: nothing re-cast
Run "option_off" $week0 @("result writer: show type 4, week 0, match 2") @("the third brand's night") $false @() "" $ten


# ---- 6b: custom shows as brands (NXT, base RAW, on Tuesdays)
$nxtTen = "110:2,145:2,279:2,102:2,176:2,125:2,276:2,160:2,56:2,297:2"
$nxtFile = @("show=nxt") + ($nxtTen.Split(',') | ForEach-Object { "member=" + $_.Split(':')[0] + ",nxt" })
$nxtWeek = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 6000") + (Sim 4) + @("wait 4000", "where") + (Sim 4) + @("wait 4000", "where") + (Sim 3) + @("wait 4000", "where")
# 5. NXT its own brand with ten members: its Tuesday re-cast with them; ECW (nobody else on 2) keeps the game's Superstars card
Run "nxt_night" $nxtWeek @("the third brand's night \(show:nxt day 169\) - 4 of 4 matches re-cast with its 10 members", "a one on one: not 3 of its women free", "the third brand's night \(superstars day 171\) - 0 members, 8 needed") @() $true @() "" $nxtTen @("tue=nxt") $nxtFile
# 6. EDIT SHOWS - NXT's page: BRAND -> ITS OWN, SAVE CHANGES
$toNxt = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 300", "wait 4000", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 800", "press A 300", "wait 4000")  # (the list: RAW, SMACKDOWN, SUPERSTARS, PAY-PER-VIEW, ECW, HALLOWEEN HAVOC, NXT)
$toBrandRow = @(); 1..10 | ForEach-Object { $toBrandRow += @("press DOWN", "wait 600") }
Run "nxt_brand_row" ($toNxt + $toBrandRow + @("press RIGHT", "wait 1000", "press DOWN", "wait 600", "press DOWN", "wait 600", "press A 300", "wait 4000", "where")) @("show nxt - its own brand \(written by the editor\)") @() $true @() "" "" @("tue=nxt") @() "shows"
# 7. EDIT BRANDS with NXT a brand: its card (the fourth), ADD SUPERSTAR two, back, X - release them, A; BACK, the question's YES
$toCards = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 300", "wait 4000", "press DOWN", "wait 800", "press DOWN", "wait 800", "press DOWN", "wait 1500")
Run "nxt_card" ($toCards + @("press A 300", "wait 3000", "press X 300", "wait 2500", "press A 300", "wait 700", "press DOWN", "wait 700", "press A 300", "wait 700", "press START 300", "wait 3000", "press B 300", "wait 3000", "press X 300", "wait 3000", "press A 300", "wait 3000", "press B 300", "wait 3000", "press A 300", "wait 10000", "where")) @("to the custom brand nxt", "ADD SUPERSTAR to NXT: 2 moved", "brand nxt released - 2 members back to RAW", "EDIT BRANDS left after changes - the hub's save started") @() $true @() "" "" @("tue=nxt") @("show=nxt") "brands"



# ---- 6c: MY WWE's BRAND page with the custom brands (NXT a brand): Alicia Fox (297) - Y marks NXT, X joins it
$toPicker = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where")
1..6 | ForEach-Object { $toPicker += @("press DOWN", "wait 1200") }
$toPicker += @("press A 300", "wait 3500", "press A 300", "wait 4500", "press A 300", "wait 4500", "where")
Run "picker_join" ($toPicker + @("press Y 300", "wait 3000", "where", "press X 300", "wait 4000", "where", "press B 300", "wait 3000", "where")) @("MY WWE's BRAND page - ALICIA FOX \(297\) to the custom brand nxt") @() $true @() "every:3:60" "" @("tue=nxt") @("show=nxt")
# 6c: Alicia Fox the Divas champion (test aid): the game's ECW logo - the game's own "can not belong" message, her brand kept; X refused too
$env:SVR2011_TEST_SET_HOLDER = "11:297"
Run "picker_refuse" ($toPicker + @("press RIGHT", "wait 1500", "press RIGHT", "wait 1500", "press A 300", "wait 4000", "where", "press A 300", "wait 2000", "press Y 300", "wait 1500", "press X 300", "wait 3000", "where")) @("test - title 11 held by 297", "MY WWE's BRAND page - ALICIA FOX \(297\) holds title 11: the custom brand refused") @("to the custom brand nxt", "ALICIA FOX \(297\) 0 -> 2") $true @() "every:2:60" "" @("tue=nxt") @("show=nxt")
$env:SVR2011_TEST_SET_HOLDER = $null
# 6c: an NXT member (Alicia Fox) picks SMACKDOWN with the game's logos: she leaves NXT
Run "picker_leave" ($toPicker + @("press RIGHT", "wait 1500", "press A 300", "wait 4000", "where")) @("MY WWE's BRAND page - ALICIA FOX \(297\) 2 -> \d by the game's logos") @() $true @() "" "297:2" @("tue=nxt") @("show=nxt", "member=297,nxt")


# ---- 6d: pay-per-views of ECW and of a custom brand (month 6: day 195; the day aid on SmackDown's day 193, simulated)
$script:day = "193"
$toPpv = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 6000") + (Sim 5) + @("wait 6000", "press A 300", "wait 8000", "where")
$ppvWords = "ppv-brands=both,both,both,both,both,both,{0},both,both,both,both,both"
Run "ppv_ecw" $toPpv @("the third brand's night \(ppv ecw day 195\) - \d of 6 matches re-cast with its 10 members") @() $true @(($ppvWords -f "ecw")) "" $ten
Run "ppv_nxt" $toPpv @("the third brand's night \(ppv nxt day 195\) - \d of 6 matches re-cast with its 10 members") @() $true @(($ppvWords -f "show:nxt")) "" $nxtTen @("tue=nxt") $nxtFile
Run "ppv_ecw_few" $toPpv @("the third brand's night \(ppv ecw day 195\) - 5 members, 8 needed") @("matches re-cast") $true @(($ppvWords -f "ecw")) "" "110:2,145:2,279:2,102:2,176:2"
$script:day = $null
# polish: the PAY-PER-VIEW page with ECW's nights and ten members - "ECW - 14 FOR A FULL PAY-PER-VIEW" (shots)
Run "ppv_page_note" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 300", "wait 6000", "press DOWN", "wait 5000", "where") @("CREATE PAY-PER-VIEW chosen") @() $true @("ppv-brands=ecw,ecw,ecw,ecw,ecw,ecw,ecw,ecw,ecw,ecw,ecw,ecw") "every:3:40" $ten @() @() "ppv"

