# The tournaments' second round of hidden launches. -Chain A: runs\svrtest\game with ud; -Chain B: game2 with ud2.
# Each launch: a new test save (unless -Keep), the files it needs, the route, the log lines kept in a summary, the run
# folder deleted. The chain stops at the first launch whose expected lines are not all in the log.
param([string]$Chain = "A")
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud"  # (1 Dec: every chain in game2 - game is another chat's; ud2 is gone)
$summary = "$kit\proof\tournament\round2_$Chain.txt"
New-Item -ItemType Directory -Force "$kit\proof\tournament" | Out-Null
Set-Content $summary -Value "round 2, chain $Chain" -Encoding utf8
# (never a build older than the sources: seen once - a launch ran the build from before a fix)
$src = Get-ChildItem "$PSScriptRoot\..\..\src" -File | Sort-Object LastWriteTime | Select-Object -Last 1
if ((Get-Item $dbg).LastWriteTime -lt $src.LastWriteTime) { Add-Content $summary "OFF PLAN: the debug build ($((Get-Item $dbg).LastWriteTime)) is older than $($src.Name) ($($src.LastWriteTime)) - nothing launched" -Encoding utf8; Write-Output "STALE BUILD - nothing launched"; return }
$head = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 6000")
function Sim($n) { $r = @(); 0..($n - 1) | ForEach-Object { $r += @("press X 300", "wait 5000"); if ($_ -lt $n - 1) { $r += @("press DOWN", "wait 1500") } }; $r += @("press X 300", "wait 4000", "press LEFT", "wait 1500", "press A 300", "wait 30000", "where"); return $r }
$saveSteps = @("wait 2000", "press B 300", "wait 3000", "press B 300", "wait 5000", "press LEFT", "wait 2500", "press A 300", "wait 14000", "press A 300", "wait 8000", "where")
$vars = "SVR2011_TEST_EXTRA_PPV_MATCHES", "SVR2011_TEST_EXTRA_TYPE", "SVR2011_TEST_IMAGE_DATA", "SVR2011_TEST_HUB_TABLES", "SVR2011_TEST_EXTRA_SHOWS", "SVR2011_TEST_PAIR", "SVR2011_TEST_LOSE", "SVR2011_TEST_VACATE", "SVR2011_TEST_UNIVERSE_OWNCARD", "SVR2011_TEST_EDIT_GOTO", "SVR2011_TEST_UNIVERSE_STRINGS", "SVR2011_TEST_HOLDER", "SVR2011_TEST_CONTENDER", "SVR2011_TEXTURE_HASH_LOG", "SVR2011_TEST_UNIVERSE_SCENES", "SVR2011_TEST_KEEPERS", "SVR2011_TEST_ROSTER_DUMP"
function Launch([string]$name, [string[]]$route, [string[]]$tournaments, [hashtable]$env = @{}, [string[]]$expect = @(), [switch]$Keep, [string]$plan = "", [string]$shots = "", [string[]]$matches = @(), [int]$wait = 600, [string[]]$titles = @(), [string[]]$divisions = @(), [string[]]$extra = @(), [string]$mods = "") {
    if (-not $Keep) {
        robocopy "$kit\Saves_fresh" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
        New-Item -ItemType Directory -Force "$ud\Saves\.universe" | Out-Null
        if ($tournaments) { Set-Content "$ud\Saves\.universe\extra_tournaments.txt" -Value $tournaments -Encoding ascii }
        if ($plan) { Set-Content "$ud\Saves\.universe\extra_plan.txt" -Value $plan -Encoding ascii }
        if ($matches) { Set-Content "$ud\Saves\.universe\extra_matches.txt" -Value $matches -Encoding ascii }
        if ($titles) { Set-Content "$ud\Saves\.universe\extra_titles.txt" -Value $titles -Encoding ascii }
        if ($divisions) { Set-Content "$ud\Saves\.universe\extra_divisions.txt" -Value $divisions -Encoding ascii }
    }
    foreach ($v in $vars) { [Environment]::SetEnvironmentVariable($v, $null, "Process") }
    $env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"
    foreach ($k in $env.Keys) { [Environment]::SetEnvironmentVariable($k, $env[$k], "Process") }
    $file = "$kit\r2_$name.txt"; Set-Content $file -Value $route -Encoding ascii
    $a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "r2$name", "--wait", "$wait", "--quit", "6s", "--arg", "--extra_universe=true")
    $a += @("--slot", "2")
    if ($shots) { $a += @("--arg", "--dbg_from=start", "--arg", "--dbg_shot=$shots") }
    foreach ($x in $extra) { $a += @("--arg", $x) }
    if ($mods) { $a += @("--mods", $mods) }
    $out = "$kit\r2_$name.run.txt"
    & $svr @a *> $out
    $m = Select-String -Path $out -Pattern '"folder":\s+"(.+)"'
    $d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
    $log = if ($d) { "$d\game.log" } else { "" }
    Add-Content $summary "`n==== $name" -Encoding utf8
    $ok = $false
    if ($log -and (Test-Path $log)) {
        if ($name -eq "loadpic") {  # (every hashed upload from the match's start on: the loading screen's among them)
            $all = Get-Content $log; $from = ($all | Select-String -Pattern "match: rule" | Select-Object -First 1).LineNumber
            if (-not $from) { $from = 1 }
            $all[($from - 1)..($all.Count - 1)] | Where-Object { $_ -match "texture hash|match: rule|load" } | Set-Content "$kit\proof\loading_hashes.txt" -Encoding utf8 }
        if ($name -eq "showload") { New-Item -ItemType Directory -Force "$kit\proof\loading" | Out-Null; Select-String -Path $log -Pattern "format 20 1024x512|loading picture|loading / VS pictures|loading screen pictures|match: rule" | ForEach-Object { $_.Line } | Set-Content "$kit\proof\loading\show_load_log.txt" -Encoding utf8 }
        if ($name -eq "mcheck") { New-Item -ItemType Directory -Force "$kit\proof\scenes" | Out-Null; Copy-Item $log "$kit\proof\scenes\mcheck_game.log" }
        if ($name -eq "looksd2") { Select-String -Path $log -Pattern "texture hash|video mode|is_hi_def|display" | ForEach-Object { $_.Line } | Set-Content "$kit\proof\look_sd_hashes.txt" -Encoding utf8 }
        $lines = Select-String -Path $log -Pattern "tournament|pay-per-view|rivalry|RIVALR|staff|division|DIVISION|texture copies|show mod|look |own belt|CREATE BELT|own title|side file|held by|test - string|named |TOURNAMENT|day \d+ left|place \d: |contender row|number one contender|brands. belts|title match for|contender.s match|belts -|string \d+ asked|defended here|added match|title \d+ holders|contender rows|universe edit: test|CREATE TOURNAMENT|changed - day|all steps done|own rankings|save loaded on|universe scenes|keeper|past eight|MATCHES page|simulate row|the night has|result writer|added matches. pool|roster record|pick the winner|an added match|cutscenes off|title changed|holder|match: rule|test - RAW card|own card|replaced by ours|news|crash" | ForEach-Object { $l = $_.Line; $i = $l.IndexOf('] [t'); $t = $l.Substring(11, 13) + $l.Substring($i + 9); if ($t.Length -gt 210) { $t.Substring(0, 210) } else { $t } }
        $lines | Where-Object { $_ -notmatch "changed - day" -or $_ -match "show type" } | Add-Content $summary -Encoding utf8
        $text = Get-Content $log -Raw
        $ok = $true
        foreach ($e in $expect) { if ($text -notmatch $e) { $ok = $false; Add-Content $summary "MISSING: $e" -Encoding utf8 } }
        if ($text -notmatch "script input: all steps done") { $ok = $false; Add-Content $summary "MISSING: the route's end" -Encoding utf8 }
        if ($shots) { New-Item -ItemType Directory -Force "$kit\proof\tournament\r2_$name" | Out-Null; Copy-Item "$d\shot_*.png" "$kit\proof\tournament\r2_$name\" }
        $script:lastLog = $text
        Remove-Item $d -Recurse -Force
    } else { Add-Content $summary "NO RUN FOLDER" -Encoding utf8 }
    $t = "$ud\Saves\.universe\extra_tournaments.txt"
    if (Test-Path $t) { Add-Content $summary ("file: " + ((Get-Content $t | Where-Object { $_ -notmatch '^#' }) -join " ;; ")) -Encoding utf8 }
    Add-Content $summary ("result: " + $(if ($ok) { "as expected" } else { "OFF PLAN" })) -Encoding utf8
    Remove-Item $file, $out -Force -ErrorAction SilentlyContinue
    return $ok
}
if ($Chain -eq "A") {
    if (-not (Launch "vacant" ($head + (Sim 5)) @("Open|raw|5|1|4|0|1|0|175,272||0|0|0|-1|0|0") @{ SVR2011_TEST_VACATE = "5" } @("the final, for the vacant title", "won by (175|272)", "title 5 holders (175|272)/512 \(were 512/512\)"))) { return }
    $swapRoute = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 5000", "press DOWN", "wait 1500", "press RIGHT", "wait 5000", "press DOWN", "wait 1500", "press LEFT", "wait 5000", "where")
    if (-not (Launch "swap" $swapRoute @("KOTR|raw|0|0|4|0|0|0|110,160,279,161||0|0|0|-1|84|84") @{ SVR2011_TEST_EDIT_GOTO = "tournaments" } @("TOURNAMENTS chosen") -shots ((0..22 | ForEach-Object { 60 + 2 * $_ }) -join ","))) { return }
    $now = (Get-Content "$ud\Saves\.universe\extra_tournaments.txt" | Where-Object { $_ -notmatch '^#' }) -join ""
    if ($now -match "\|110,160,279,161\|") { Add-Content $summary "OFF PLAN: the swap changed nobody" -Encoding utf8; return }
    if (-not (Launch "qualifying" ($head + (Sim 8) + (Sim 3) + (Sim 4) + @("wait 8000", "where")) @("Q4|raw|0|0|4|1|0|0|110,175,161,218,160,102,104,279||0|0|0|-1|0|0") @{} @("raw day 84: 110 against 175", "raw day 84: 104 against 279", "raw day 91: \d+ against \d+"))) { return }
    $makeRoute = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 4000", "press A 200", "wait 6000", "type Big Sixteen", "wait 3000", "key ENTER", "wait 6000", "press DOWN", "wait 1000", "press DOWN", "wait 1000", "press DOWN", "wait 1000", "press RIGHT", "wait 1500", "press DOWN", "wait 1000", "press RIGHT", "wait 1500", "press DOWN", "wait 2500", "press A 200", "wait 7000", "where")
    if (-not (Launch "make16" $makeRoute @() @{ SVR2011_TEST_EDIT_GOTO = "tournament" } @("made - raw, title 0, 16 people \(a qualifying night first\)") -shots ((0..24 | ForEach-Object { 70 + 2 * $_ }) -join ","))) { return }
    $ids = if ($script:lastLog -match "the #1 contender's place: ([0-9,]+)") { $Matches[1] } else { "" }
    if (-not $ids) { Add-Content $summary "OFF PLAN: no people in the log" -Encoding utf8; return }
    [void](Launch "twonights" ($head + (Sim 8) + (Sim 3) + (Sim 4) + @("wait 8000", "where")) @("Big Sixteen|raw|0|0|8|1|0|0|$ids||0|0|0|-1|0|0") @{} @("raw day 84: \d+ against \d+", "raw day 91: \d+ against \d+"))
} elseif ($Chain -eq "C") {
    # the final's night: the game's own contender match for the same title is a plain match, the row is the final's
    if (-not (Launch "strip" ($head + (Sim 5)) @("Shot|raw|0|0|4|0|1|0|160,161||0|0|0|-1|0|0") @{} @("is a plain match tonight", "won by (160|161)"))) { return }
    $rows = [regex]::Matches($script:lastLog, "contender rows (\d+) ")
    Add-Content $summary ("the title's row at the end: " + $(if ($rows.Count) { $rows[$rows.Count - 1].Groups[1].Value } else { "?" })) -Encoding utf8
    # the bracket page: a stage half fought (THROUGH / OUT), and a finished tournament (WINNER)
    $pageRoute = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 6000", "press LEFT", "wait 6000", "where")
    if (-not (Launch "pages" $pageRoute @("Done Cup|smackdown|1|0|4|0|1|1|275,103|275|0|12|0|275|0|84", "Big Sixteen|raw|0|0|8|1|0|4|110,117,279,282,161,281,160,265,104,179,102,218,145,175,272,261|117,279,161,265|0|0|0|-1|0|84") @{ SVR2011_TEST_EDIT_GOTO = "tournaments" } @("TOURNAMENTS chosen \(2\)") -shots ((0..14 | ForEach-Object { 64 + 2 * $_ }) -join ","))) { return }
    # a save on the day after the first round, with shots of the leaving (what the game asks)
    $leave = @("wait 3000", "press B 300", "wait 4000", "press B 300", "wait 6000", "press LEFT", "wait 3000", "press A 300", "wait 5000", "press LEFT", "wait 3000", "press A 300", "wait 20000", "press A 300", "wait 8000", "where")
    $before = (Get-Item "$kit\Saves_fresh\SaveData.dat").LastWriteTime
    if (-not (Launch "save1" ($head + (Sim 6) + $leave) @("Keep|raw|0|0|4|0|0|0|110,160,279,161||0|0|0|-1|0|0") @{} @("Keep. - \d+ beat \d+") -shots ((0..11 | ForEach-Object { 140 + 5 * $_ }) -join ","))) { return }
    $written = (Get-Item "$ud\Saves\SaveData.dat").LastWriteTime
    Add-Content $summary ("the game's save file: " + $(if ($written -gt $before) { "written $written" } else { "NOT written" }) + "; sav head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.sav" -ErrorAction SilentlyContinue | Where-Object { $_ -match '^save ' })) -Encoding utf8
    if ($written -le $before) { Add-Content $summary "OFF PLAN: the game did not write its save" -Encoding utf8; return }
    Remove-Item "$kit\ud2_old" -Recurse -Force -ErrorAction SilentlyContinue
    robocopy "$ud\Saves" "$kit\ud2_old" /E /XD .universe /NFL /NDL /NJH /NJS /NP | Out-Null
    if (-not (Launch "save2" ($head + (Sim 3) + (Sim 4) + @("wait 6000") + (Sim 5) + $leave) @() @{} @("tournaments - 1 with this save", "won by \d+") -Keep)) { return }
    $written2 = (Get-Item "$ud\Saves\SaveData.dat").LastWriteTime
    Add-Content $summary ("second save: " + $(if ($written2 -gt $written) { "written" } else { "NOT written" }) + "; sav head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.sav" | Where-Object { $_ -match '^save ' }) + "  bak head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.bak" -ErrorAction SilentlyContinue | Where-Object { $_ -match '^save ' })) -Encoding utf8
    robocopy "$kit\ud2_old" "$ud\Saves" /E /NFL /NDL /NJH /NJS /NP | Out-Null
    [void](Launch "oldsave" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where") @() @{} @("tournaments - 1 with this save") -Keep)
    Remove-Item "$kit\ud2_old" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "D") {
    # the older save: a save after the first round, a newer save after the final, the older file back; and the take-off question
    $leave = @("wait 3000", "press B 300", "wait 4000", "press B 300", "wait 6000", "press LEFT", "wait 3000", "press A 300", "wait 5000", "press LEFT", "wait 3000", "press A 300", "wait 20000", "press A 300", "wait 8000", "where")
    $before = (Get-Item "$kit\Saves_fresh\SaveData.dat").LastWriteTime
    if (-not (Launch "save1" ($head + (Sim 6) + $leave) @("Keep|raw|0|0|4|0|0|0|110,160,279,161||0|0|0|-1|0|0", "Done Cup|smackdown|1|0|4|0|1|1|275,103|275|0|12|0|275|0|0") @{} @("Keep. - \d+ beat \d+") -plan "mon=raw")) { return }
    $written = (Get-Item "$ud\Saves\SaveData.dat").LastWriteTime
    Add-Content $summary ("the game's save file: " + $(if ($written -gt $before) { "written $written" } else { "NOT written" }) + "; sav head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.sav" -ErrorAction SilentlyContinue | Where-Object { $_ -match '^save ' })) -Encoding utf8
    $sideHead = { param($f) if (Test-Path $f) { $b = [IO.File]::ReadAllBytes($f); "day " + (($b[8] -shl 24) + ($b[9] -shl 16) + ($b[10] -shl 8) + $b[11]) + " hash " + (($b[16..19] | ForEach-Object { $_.ToString("X2") }) -join "") } else { "none" } }
    Add-Content $summary ("side file: " + (& $sideHead "$ud\Saves\.universe\extra.bin") + "  the one before: " + (& $sideHead "$ud\Saves\.universe\extra.bak")) -Encoding utf8
    if ($written -le $before) { Add-Content $summary "OFF PLAN: the game did not write its save" -Encoding utf8; return }
    Remove-Item "$kit\ud2_old" -Recurse -Force -ErrorAction SilentlyContinue
    robocopy "$ud\Saves" "$kit\ud2_old" /E /XD .universe /NFL /NDL /NJH /NJS /NP | Out-Null
    if (-not (Launch "save2" ($head + (Sim 3) + (Sim 4) + @("wait 6000") + (Sim 5) + $leave) @() @{} @("tournaments - 2 with this save", "won by \d+") -Keep)) { return }
    $written2 = (Get-Item "$ud\Saves\SaveData.dat").LastWriteTime
    Add-Content $summary ("second save: " + $(if ($written2 -gt $written) { "written" } else { "NOT written" }) + "; sav head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.sav" | Where-Object { $_ -match '^save ' }) + "  bak head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.bak" -ErrorAction SilentlyContinue | Where-Object { $_ -match '^save ' })) -Encoding utf8
    $sideHead = { param($f) if (Test-Path $f) { $b = [IO.File]::ReadAllBytes($f); "day " + (($b[8] -shl 24) + ($b[9] -shl 16) + ($b[10] -shl 8) + $b[11]) + " hash " + (($b[16..19] | ForEach-Object { $_.ToString("X2") }) -join "") } else { "none" } }
    Add-Content $summary ("side file: " + (& $sideHead "$ud\Saves\.universe\extra.bin") + "  the one before: " + (& $sideHead "$ud\Saves\.universe\extra.bak")) -Encoding utf8
    if ($written2 -le $written) { Add-Content $summary "OFF PLAN: the second save was not written" -Encoding utf8; return }
    robocopy "$kit\ud2_old" "$ud\Saves" /E /NFL /NDL /NJH /NJS /NP | Out-Null
    $old = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 8000", "press X 300", "wait 12000", "press B 300", "wait 4000", "where")
    [void](Launch "oldsave" $old @() @{ SVR2011_TEST_EDIT_GOTO = "tournaments" } @("tournaments - 2 with this save \(day \d+, the copy kept from the save before\)") -Keep -shots ((0..11 | ForEach-Object { 70 + 3 * $_ }) -join ","))
    Remove-Item "$kit\ud2_old" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "E") {
    # the question after X on a finished tournament (the files as the launch before left them)
    $old = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 8000", "press X 300", "wait 12000", "press B 300", "wait 4000", "where")
    [void](Launch "question" $old @() @{ SVR2011_TEST_EDIT_GOTO = "tournaments" } @("TOURNAMENTS chosen") -Keep -shots ((0..13 | ForEach-Object { 60 + 2 * $_ }) -join ","))
} elseif ($Chain -in "F", "Fp") {
    # brand-exclusive pay-per-views: the page; then a month by simulation with month 3's event RAW's
    $page = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 5000",
        "press DOWN", "wait 1200", "press DOWN", "wait 1200", "press DOWN", "wait 2500", "press A 200", "wait 5000", "press DOWN", "wait 1500", "press RIGHT", "wait 5000")
    1..11 | ForEach-Object { $page += @("press DOWN", "wait 1000") }
    $page += @("wait 3000", "press RIGHT", "wait 1200", "press RIGHT", "wait 5000", "press B 200", "wait 4000", "where")
    if (-not (Launch "ppvpage" $page @() @{ SVR2011_TEST_EDIT_GOTO = "shows" } @("pay-per-view brands - both,both,smackdown,raw,both") -shots ((0..23 | ForEach-Object { 60 + 3 * $_ }) -join ","))) { return }
    Add-Content $summary ("matches file: " + ((Get-Content "$ud\Saves\.universe\extra_matches.txt" | Where-Object { $_ -notmatch '^#' }) -join " ;; ")) -Encoding utf8
    if ($Chain -eq "Fp") { return }
    $month = $head
    1..4 | ForEach-Object { $month += (Sim 4) + (Sim 3) + (Sim 4) }
    $month += (Sim 6) + @("wait 8000", "where")
    [void](Launch "ppvmonth" $month @() @{} @("the pay-per-view is the other brand's", "in place of the other brand's title match", "pay-per-view left - title") -matches @("ppv-brands=both,both,both,raw,both,both,both,both,both,both,both,both") -wait 1100)
} elseif ($Chain -eq "Fs") {
    # a month by simulation with month 3's event SmackDown's
    $month = $head
    1..4 | ForEach-Object { $month += (Sim 4) + (Sim 3) + (Sim 4) }
    $month += (Sim 6) + @("wait 8000", "where")
    [void](Launch "ppvmonth" $month @() @{ SVR2011_TEST_UNIVERSE_STRINGS = "27100-27131,27220-27231" } @("in place of the other brand's title match", "is the main event", "pay-per-view left - title", "test - string 27103") -matches @("ppv-brands=both,both,both,smackdown,both,both,both,both,both,both,both,both") -wait 1100)
} elseif ($Chain -eq "S") {
    # the pay-per-view's name strings, read once in the hub
    [void](Launch "strings" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where") @() @{ SVR2011_TEST_UNIVERSE_STRINGS = "27100-27131,27220-27231" } @("test - string 27103"))
} elseif ($Chain -eq "N") {
    # CREATE PAY-PER-VIEW: the first event named with the keyboard, set to RAW; then the ticker
    $route = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 5000",
        "press Y 200", "wait 6000", "type Night of Glory", "wait 3000", "key ENTER", "wait 6000", "press RIGHT", "wait 5000", "press B 200", "wait 5000", "press B 200", "wait 40000", "where")
    [void](Launch "ppvname" $route @() @{ SVR2011_TEST_EDIT_GOTO = "ppv" } @("CREATE PAY-PER-VIEW chosen", 'named "NIGHT OF GLORY"', "pay-per-view brands - both,both,both,raw") -shots ((0..29 | ForEach-Object { 62 + 3 * $_ }) -join ","))
    Add-Content $summary ("matches file: " + ((Get-Content "$ud\Saves\.universe\extra_matches.txt" | Where-Object { $_ -notmatch '^#' }) -join " ;; ")) -Encoding utf8
} elseif ($Chain -eq "N2") {
    # the ticker with the name in the file from the start (the files as the launch before left them)
    [void](Launch "ppvticker" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 45000", "where") @() @{ SVR2011_TEST_EDIT_GOTO = "ppv" } @("string 272\d\d asked") -Keep -shots ((0..17 | ForEach-Object { 58 + 3 * $_ }) -join ","))
} elseif ($Chain -eq "B1") {
    # a show's own belt: NXT (on RAW, Tuesday) with the Hardcore title as its mid-card belt, a champion by the test aid;
    # RAW simulated, then NXT - its cards about title 8, a title match for it, the holder after
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    [void](Launch "ownbelt" ($head + (Sim 4) + (Sim 4) + @("wait 6000", "where")) @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp"; SVR2011_TEST_HOLDER = "8:175" } @("the day's show defends its own belts", "title 8") -plan "tue=nxt" -matches @("show:nxt=weekly,shown") -titles @("show:nxt=-,-,HARDCORE,-"))
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "R") {
    # the contender rows with a moved belt: RAW's mid-card belt the Million Dollar title (held by 261 in the test save),
    # its contender written by the aid, RAW's four cards about it, RAW's title matches weekly
    $cards = "1:0:0=0,13,0,110/0,160/1;1:0:1=0,13,0,279/0,161/1;1:0:2=0,13,0,102/0,145/1;1:0:3=0,13,0,218/0,175/1"
    [void](Launch "rows" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 15000", "where") @() @{ SVR2011_TEST_CONTENDER = "13:104,11:292"; SVR2011_TEST_UNIVERSE_OWNCARD = $cards } @("contender row of title 13 place 0: the game 6 - the port 6", "a title match for title 13: champion 261 against the number one contender 104") -matches @("raw=weekly,game") -titles @("raw=WWE,UNIFIED_TAG,MILLION,DIVAS", "smackdown=WHC,UNIFIED_TAG,IC,WOMENS"))
} elseif ($Chain -eq "B2") {
    # CREATE BELT on the page (NXT, mid-card, the Hardcore title), then RAW and NXT simulated with the files as the page left them
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    $page = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 5000",
        "press RIGHT", "wait 2000", "press DOWN", "wait 1200", "press RIGHT", "wait 1200", "press RIGHT", "wait 2500", "press DOWN", "wait 1500", "press RIGHT", "wait 4000",
        "press DOWN", "wait 2000", "press A 200", "wait 6000", "press UP", "wait 4000", "press B 200", "wait 4000", "where")
    if (-not (Launch "beltpage" $page @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp"; SVR2011_TEST_EDIT_GOTO = "belt" } @("CREATE BELT chosen", "show nxt - place 2: title 8 is its own belt, vacant") -plan "tue=nxt" -matches @("show:nxt=weekly,shown") -shots ((0..19 | ForEach-Object { 62 + 3 * $_ }) -join ","))) { return }
    Add-Content $summary ("titles file: " + ((Get-Content "$ud\Saves\.universe\extra_titles.txt" | Where-Object { $_ -notmatch '^#' }) -join " ;; ")) -Encoding utf8
    [void](Launch "beltnight" ($head + (Sim 4) + (Sim 4) + @("wait 6000", "where")) @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @("the day's show defends its own belts") -Keep)
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "B3") {
    # an own belt's name (in the file at the start: the game's own strings for the title read by the aid; then typed
    # anew on the page) and CREATE TOURNAMENT for it
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 5000",
        "press RIGHT", "wait 2000", "press DOWN", "wait 1200", "press RIGHT", "wait 1200", "press RIGHT", "wait 4000",
        "press Y 200", "wait 6000", "type North American Title", "wait 3000", "key ENTER", "wait 7000", "press B 200", "wait 4000",
        "press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 2500", "press A 200", "wait 6000", "type Crown", "wait 3000", "key ENTER", "wait 7000")
    1..5 | ForEach-Object { $r += @("press RIGHT", "wait 1000") }
    $r += @("wait 2000", "press DOWN", "wait 1200", "press RIGHT", "wait 3500", "press DOWN", "wait 1200", "press DOWN", "wait 1000", "press DOWN", "wait 1000", "press DOWN", "wait 2500", "press A 200", "wait 9000", "where")
    if (-not (Launch "beltname" $r @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp"; SVR2011_TEST_EDIT_GOTO = "belt"; SVR2011_TEST_UNIVERSE_STRINGS = "776-776,929-929,12415-12415,27168-27168" } @('title 8 - named "North American Title"', "CREATE TOURNAMENT - START: made", "prize the vacant title") -plan "tue=nxt" -matches @("show:nxt=weekly,shown") -titles @("show:nxt=-,-,HARDCORE,-", "name:HARDCORE=Iron Belt") -shots ((0..27 | ForEach-Object { 62 + 3 * $_ }) -join ","))) { return }
    Add-Content $summary ("titles file: " + ((Get-Content "$ud\Saves\.universe\extra_titles.txt" | Where-Object { $_ -notmatch '^#' }) -join " ;; ")) -Encoding utf8
    # the files as left: RAW, NXT (the semi-finals), Superstars, SmackDown, RAW, NXT (the final for the vacant belt),
    # Superstars, SmackDown, RAW, NXT (the champion's first defence)
    $weeks = $head + (Sim 4) + (Sim 6) + (Sim 3) + (Sim 4) + (Sim 4) + (Sim 5) + (Sim 3) + (Sim 4) + (Sim 4) + (Sim 4) + @("wait 6000", "where")
    [void](Launch "beltcrown" $weeks @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @("the final, for the vacant title", "won by \d+", "title 8 holders \d\d\d/512 \(were 512/512\)", "a title match for title 8: champion") -Keep -wait 1000)
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "B4") {
    # an own belt with a champion: NXT's first night makes a contender for it, a week later a save on NXT's day;
    # then the save loaded - the belt's contender back from the side file - and NXT's night simulated
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    $leave = @("wait 3000", "press B 300", "wait 4000", "press B 300", "wait 6000", "press LEFT", "wait 3000", "press A 300", "wait 5000", "press LEFT", "wait 3000", "press A 300", "wait 20000", "press A 300", "wait 8000", "where")
    $before = (Get-Item "$kit\Saves_fresh\SaveData.dat").LastWriteTime
    $first = $head + (Sim 4) + (Sim 4) + (Sim 3) + (Sim 4) + (Sim 4) + $leave
    if (-not (Launch "beltcontender" $first @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp"; SVR2011_TEST_HOLDER = "8:175" } @("its winner is the number one contender", "day 85 left - a #1 contender's match for title 8 .*kind 10", "the own belts' contender rows written with the save: title 8: (?!512)\d+/") -plan "tue=nxt" -matches @("show:nxt=weekly,shown") -titles @("show:nxt=-,-,HARDCORE,-") -wait 900)) { return }
    $written = (Get-Item "$ud\Saves\SaveData.dat").LastWriteTime
    Add-Content $summary ("the game's save file: " + $(if ($written -gt $before) { "written $written" } else { "NOT written" })) -Encoding utf8
    if ($written -le $before) { Add-Content $summary "OFF PLAN: the game did not write its save" -Encoding utf8; return }
    [void](Launch "beltload" ($head + (Sim 4) + @("wait 6000", "where")) @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @("the own belts' contender rows read: title 8: (?!512)\d+/") -Keep)
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "V1") {
    # CREATE RIVALRY on the page (RAW, the first two of its ranking, a steel cage final for the title), then the
    # month simulated to the day after the pay-per-view: a match a week on RAW, the final, the result
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 6000",
        "type Blood Feud", "wait 3000", "key ENTER", "wait 7000", "press DOWN", "wait 1000", "press DOWN", "wait 1000", "press DOWN", "wait 1000", "press DOWN", "wait 2500",
        "press RIGHT", "wait 1000", "press RIGHT", "wait 2500", "press DOWN", "wait 1200", "press RIGHT", "wait 3500", "press DOWN", "wait 2500", "press A 200", "wait 8000", "where")
    if (-not (Launch "rivpage" $r @() @{ SVR2011_TEST_EDIT_GOTO = "rivalry" } @('rivalry "Blood Feud" made - raw', "CREATE RIVALRY - START: made") -shots ((0..17 | ForEach-Object { 62 + 3 * $_ }) -join ","))) { return }
    $month = $head + (Sim 4) + (Sim 3) + (Sim 4)
    1..3 | ForEach-Object { $month += (Sim 5) + (Sim 3) + (Sim 4) }
    $month += (Sim 7) + @("wait 8000", "where")
    [void](Launch "rivmonth" $month @() @{} @('rivalry "Blood Feud" - raw day 91', 'rivalry "Blood Feud" - .*the final', 'rivalry "Blood Feud" is over') -Keep -wait 1200)
} elseif ($Chain -eq "V2") {
    # a rivalry between John Cena and The Miz from the day before; RAW's first night has Cena in a one on one of the
    # game's (against Sheamus in the test save): that match is made theirs
    [void](Launch "rivbusy" ($head + @("wait 8000", "where")) @("#rivalry|Blood Feud|raw|139|218|0|0|111|0|0|0|-1|83|83") @{} @('rivalry "Blood Feud" - raw day 84 match \d: the game.s one on one for 139 made theirs - 218 in') -shots "50,56,62")
} elseif ($Chain -eq "D1") {
    # CREATE DIVISION on the page: a name, RAW, the mid-card title, four members, saved; then RAW's night with a
    # division written in the file (the champion 218 and four more), six matches - the refusal and a division's match
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "pressuntil DOWN universe edit: test - gone to", "wait 3000", "press A 200", "wait 5000",
        "press A 200", "wait 6000", "type Cruiser Club", "wait 3000", "key ENTER", "wait 7000", "press DOWN", "wait 1200", "press RIGHT", "wait 2500",
        "press DOWN", "wait 1000", "press DOWN", "wait 1000", "press DOWN", "wait 2000", "press A 200", "wait 3000",
        "press A 200", "wait 1200", "press DOWN", "wait 1000", "press A 200", "wait 1200", "press DOWN", "wait 1000", "press A 200", "wait 1200", "press DOWN", "wait 1000", "press A 200", "wait 3000",
        "press B 200", "wait 3000", "press DOWN", "wait 2500", "press A 200", "wait 6000", "where")
    if (-not (Launch "divpage" $r @() @{ SVR2011_TEST_EDIT_GOTO = "division" } @('division "Cruiser Club" made - raw, title 5, open, matches among its own', "CREATE DIVISION - SAVE: written") -shots ((0..21 | ForEach-Object { 62 + 3 * $_ }) -join ","))) { return }
    Add-Content $summary ("divisions file: " + ((Get-Content "$ud\Saves\.universe\extra_divisions.txt" | Where-Object { $_ -notmatch '^#' }) -join " ;; ")) -Encoding utf8
    [void](Launch "divnight" ($head + (Sim 6) + @("wait 6000", "where")) @() @{} @("created division: person \d+ is not for title 5", "a match of a division: \d+ against \d+") -matches @("raw=pay-per-view,game,6") -divisions @("division:Cruiser Club|raw|5|0|1|218,175,272,261,276"))
} elseif ($Chain -eq "L") {
    # LOOK (b): 1. RAW, Superstars, SmackDown simulated - the stock pictures copied as the hub shows them; 2. the copies
    # kept, NXT (on RAW) on Monday wearing SmackDown's look - the hub's shots; 3. the hub at 854x480 (the game's SD
    # menus) with the texture hash log - the menuSD pictures' sizes
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    Add-Content "$kit\shows_tmp\nxt\manifest.txt" "look=stock:smackdown" -Encoding ascii
    $seen = $head + (Sim 4) + (Sim 3) + (Sim 4) + @("wait 8000", "where")
    if (-not (Launch "lookseen" $seen @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @("texture copies: db0b5805ad14462c 256x128", "texture copies: fddcf97fa06aec48 256x128"))) { return }
    Add-Content $summary ("copies: " + ((Get-ChildItem "$ud\Saves\.universe\looks" -Filter "stock_*.png" -ErrorAction SilentlyContinue | ForEach-Object { $_.Name + " " + $_.Length }) -join ", ")) -Encoding utf8
    Set-Content "$ud\Saves\.universe\extra_plan.txt" -Value "mon=nxt" -Encoding ascii
    if (-not (Launch "lookworn" ($head + @("wait 8000", "where")) @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @('"NXT" \(nxt.*look stock:smackdown') -Keep -shots "44,50,56,62,68")) { return }
    [void](Launch "looksd" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 15000", "where") @() @{ SVR2011_TEXTURE_HASH_LOG = "1" } @("texture hash") -extra @("--video_mode_width=854", "--video_mode_height=480"))
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "L2") {
    # the hub at 854x480 again: the window's size and the video mode both, the hash log's lines kept
    [void](Launch "looksd2" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 15000", "where") @() @{ SVR2011_TEXTURE_HASH_LOG = "1" } @("texture hash") -extra @("--window_width=854", "--window_height=480", "--video_mode_width=854", "--video_mode_height=480"))
    $log = Get-ChildItem "$(Split-Path (Split-Path (Split-Path $svr)))\runs\svrtest" -Directory -Filter "*r2looksd2*" -ErrorAction SilentlyContinue
} elseif ($Chain -eq "S1") {
    # a show's own staff: two staff mods (the game's ring announcer models 187 / 188), NXT on Monday with both in its
    # manifest; RAW's first match of the night played to its start - the models' lookups name the show's staff
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    Add-Content "$kit\shows_tmp\nxt\manifest.txt" @("referee=staff_ref", "ring_announcer=staff_ann") -Encoding ascii
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500", "pressuntil A match: rule", "until staff mods: the show's", "wait 20000", "where")
    [void](Launch "staffshow" $r @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @("the day's show's staff - referee staff_ref", "staff mods: the show's referee is Test Referee") -plan "mon=nxt" -mods "$kit\staff_ref,$kit\staff_ann" -shots "70,76,82")
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "LP") {
    # the Universe loading pictures (LoadHD UNIV01 / UNIV02): which are RAW's, and their sizes - the hash log while
    # RAW's first match loads, then SmackDown's (simulated Monday to Friday, then its first match)
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500", "pressuntil A match: rule", "wait 25000", "where")
    [void](Launch "loadpic" $r @() @{ SVR2011_TEXTURE_HASH_LOG = "1" } @("texture hash", "match: rule") -shots "66,70,74,78,82,86")
} elseif ($Chain -eq "M1") {
    # EXTRA_UNIVERSE.md 43 (a): a private save some months in - a fresh save, then a month per launch (each week RAW 4,
    # Superstars 3, SmackDown 4; the pay-per-view 6), saved at the end of each; the next month loads that save. The
    # chain stops when the saved day did not move (the 25 Nov run that never moved). Kept: the Saves folder in the kit.
    $day = 84
    foreach ($m in 1..3) {
        $r = $head
        1..4 | ForEach-Object { $r += (Sim 4) + (Sim 3) + (Sim 4) }
        $r += (Sim 6) + @("wait 8000", "where") + $saveSteps
        if ($m -eq 1) { [void](Launch "month$m" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1" } @("changed - day 8[5-9]") -wait 1300) }
        else { [void](Launch "month$m" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1" } @("save loaded|changed - day") -Keep -wait 1300) }
        $line = (python "$PSScriptRoot\udump.py" "$ud\Saves\SaveData.dat" | Select-String "^day") -join " "
        Add-Content $summary ("save after month ${m}: " + $line) -Encoding utf8
        $now = if ($line -match '^day (\d+)') { [int]$Matches[1] } else { 0 }
        if ($now -le $day) { Add-Content $summary "OFF PLAN: the saved day did not move ($day -> $now) - stopped" -Encoding utf8; return }
        $day = $now
    }
    Remove-Item "$kit\saves_months" -Recurse -Force -ErrorAction SilentlyContinue
    robocopy "$ud\Saves" "$kit\saves_months" /E /NFL /NDL /NJH /NJS /NP | Out-Null
    Add-Content $summary "kept: $kit\saves_months (day $day)" -Encoding utf8
} elseif ($Chain -in "C1", "C2", "C3") {
    # 43 (c) CUTSCENES: the months-in save's copy (day 168, RAW). C1 the game's own, C2 RAW set OFF: the night's
    # matches played one after another (each opponent loses at 40 s). C3 OFF and a WWE title match of ours (the
    # challenger 160 as person 0, the champion losing at 40 s): the new champion's moment, shots.
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($Chain -ne "C1") { Set-Content "$ud\Saves\.universe\extra_matches.txt" -Value "raw=pay-per-view,game,no-scenes" -Encoding ascii }
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500")
    if ($Chain -eq "C3") {
        $r += @("pressuntil A match: rule", "wait 150000", "where", "press A 300", "wait 20000", "where")
        [void](Launch "scenesC3" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1"; SVR2011_TEST_LOSE = "1,40"; SVR2011_TEST_UNIVERSE_OWNCARD = "1:0:0=0,0,01,160/0,h0/1" } @("universe scenes: set-up done", "cutscenes off on day 168") -Keep -wait 500 -shots "150,165,180,190,200,210,220,230,240,250")
    } else {
        1..4 | ForEach-Object { $r += @("pressuntil A match: rule", "wait 70000", "where") }
        $exp = if ($Chain -eq "C2") { @("universe scenes: set-up done", "cutscenes off on day 168") } else { @("universe scenes: set-up done") }
        [void](Launch "scenes$Chain" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1"; SVR2011_TEST_LOSE = "1,40" } $exp -Keep -wait 900)
    }
    $t = "$ud\Saves\SaveData.dat"
} elseif ($Chain -eq "K1") {
    # EXTRA_UNIVERSE.md 32.5: stage 1 inert + keepers 1/4/5 beside the game's - the months-in save's copy, RAW's
    # night: one match played (the opponent losing at 40 s), the rest simulated, then saved
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500", "pressuntil A match: rule", "wait 110000", "where", "press A 300", "wait 25000", "where")
    $r += (Sim 3) + @("wait 8000", "where") + $saveSteps
    [void](Launch "keepers" $r @() @{ SVR2011_TEST_KEEPERS = "1"; SVR2011_TEST_LOSE = "1,40" } @("keeper 1 same", "keeper 4 same", "keeper 5 same") -Keep -wait 700 -shots "100,130,160,175,190,205,220,240,260,280,300,330,360")
    $xex = Get-ChildItem "$ud\Saves\.universe" -File | Where-Object { [IO.File]::ReadAllBytes($_.FullName) -join "," -match "88,69,88,49" }
    Add-Content $summary ("XEX1 in: " + $(if ($xex) { ($xex | ForEach-Object { $_.Name }) -join " " } else { "none" })) -Encoding utf8
    Add-Content $summary ("save after: " + ((python "$PSScriptRoot\udump.py" "$ud\Saves\SaveData.dat" | Select-String "^day") -join " ")) -Encoding utf8
} elseif ($Chain -in "X12", "X24", "X0") {
    # EXTRA_UNIVERSE.md 32.8 proof: the months-in save's copy (day 168, RAW). X12 / X24: RAW at 12 / 24 matches, the
    # MATCHES page in pages of 8 (LT / RT), picks, a simulation on page 2, PLAY from page 2, the night finished and
    # left. X0: RAW with the game's own number (the list as before), the keepers beside the game's.
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    $n = if ($Chain -eq "X12") { 12 } elseif ($Chain -eq "X24") { 24 } else { 0 }
    if ($n) { Set-Content "$ud\Saves\.universe\extra_matches.txt" -Value "raw=pay-per-view,game,$n" -Encoding ascii }
    $r = $head + @("wait 4000", "where")
    $row = { param($k) $x = @(); 1..$k | ForEach-Object { $x += @("press X 300", "wait 5500", "press DOWN", "wait 1500") }; return $x }
    if ($Chain -eq "X12") {
        $r += @("trigger R 255 300", "wait 3500", "where", "press LB+X 300", "wait 8000", "where")       # page 2: pick left, simulate its row 1
        $r += @("trigger L 255 300", "wait 3500", "press DOWN", "wait 1500", "press DOWN", "wait 1500", "press DOWN", "wait 1500", "press DOWN", "wait 1500")
        $r += @("press RB+X 300", "wait 8000", "where")                                                    # page 1 row 5 (an added match): pick right
        # page 1 finished (the cursor to its top, each row simulated - played ones do nothing), then PLAY on page 2:
        # its first unplayed match is the night's next (the game's A acts on the cursor's match)
        $r += @("press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 1200", "press UP", "wait 1200") + (& $row 8)
        $r += @("trigger R 255 300", "wait 3500", "where", "pressuntil A match: rule", "wait 110000", "where", "press A 300", "wait 25000", "where")  # PLAY from page 2
        $r += @("trigger R 255 300", "wait 3500") + (& $row 4)
    } elseif ($Chain -eq "X24") {
        $r += @("trigger R 255 300", "wait 3500", "where", "trigger R 255 300", "wait 3500", "where")
        $r += (& $row 8) + @("trigger L 255 300", "wait 3500") + (& $row 8) + @("trigger L 255 300", "wait 3500") + (& $row 8)
    } else {
        $r += (& $row 4)
    }
    $r += @("press LEFT", "wait 1500", "press A 300", "wait 30000", "where")
    $exp = if ($n) { @("MATCHES page 2 of", "changed - day 171") } else { @("changed - day 171") }
    if ($Chain -eq "X12") { $exp += @("simulate row 1 = match 9", "pick the winner") }
    [void](Launch "pages$Chain" $r @() @{ SVR2011_TEST_KEEPERS = "1"; SVR2011_TEST_LOSE = "1,40"; SVR2011_TEST_UNIVERSE_SCENES = "1"; SVR2011_TEST_ROSTER_DUMP = "1" } $exp -Keep -wait 900 -shots "30,36,42,48,54,60,66,72,80,90,100,115,130,150,170,200,230,260,300,340")
} elseif ($Chain -eq "M3") {
    # 43 (a): the months-in save's copy; the night's matches played one after another (each opponent loses at 40 s;
    # A pressed through the results until the next match's rule line) - which picker took what at each
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500")
    1..4 | ForEach-Object { $r += @("pressuntil A match: rule", "wait 70000", "where") }
    [void](Launch "scenes4" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1"; SVR2011_TEST_LOSE = "1,40" } @("universe scenes: set-up done") -Keep -wait 900)
} elseif ($Chain -eq "M2") {
    # 43 (a): the months-in save's copy; the day's first match played (the idle player's opponent loses at 40 s),
    # shots - which picker took what, scenes and their people
    robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500", "pressuntil A match: rule", "wait 90000", "where")
    [void](Launch "scenes" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1"; SVR2011_TEST_LOSE = "1,40" } @("universe scenes: set-up done") -Keep -wait 700 -shots "60,66,72,78,84,90,96,102,110,120")
} elseif ($Chain -eq "P2") {
    # EXTRA_UNIVERSE.md 42.1: a show's own loading picture - NXT on Monday with a test load.dds (two plain colours,
    # made in the kit); the night's first match started - the swap's line, a 1024x512 DXT5 upload, shots
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    Copy-Item "$kit\loadpic_test\load.dds" "$kit\shows_tmp\nxt\load.dds"
    $r = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where", "press A 300", "wait 2500", "pressuntil A match: rule", "wait 25000", "where")
    [void](Launch "showload" $r @() @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp"; SVR2011_TEXTURE_HASH_LOG = "1" } @("the show's loading picture", "match: rule") -plan "mon=nxt" -shots "62,66,70,74,78,82,86")
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
} elseif ($Chain -eq "M0") {
    # the months run's check: a fresh save, RAW simulated (as M1 starts), then the save steps - shots and the whole log kept
    $r = $head + (Sim 4) + @("wait 8000", "where") + $saveSteps
    [void](Launch "mcheck" $r @() @{ SVR2011_TEST_UNIVERSE_SCENES = "1" } @("day 84 left|day 8[5-9]") -wait 400 -shots "20,30,40,50,60,70,80,90,100,110,120,130,140,150,160,170")
    Add-Content $summary ("save after: " + ((python "$PSScriptRoot\udump.py" "$ud\Saves\SaveData.dat" | Select-String "^day") -join " ")) -Encoding utf8
} else {
    Remove-Item "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue; Copy-Item "$kit\shows_edit" "$kit\shows_tmp" -Recurse
    if (-not (Launch "custom" ($head + (Sim 4) + (Sim 6)) @("NXT Cup|show:nxt|0|0|4|0|0|0|110,160,279,161||0|0|0|-1|0|0") @{ SVR2011_TEST_EXTRA_SHOWS = "$kit\shows_tmp" } @("show:nxt day 85: 110 against 160", "110 beat 160|160 beat 110") -plan "tue=nxt")) { return }
    if (-not (Launch "twoatonce" ($head + (Sim 6) + (Sim 3) + (Sim 6)) @("Raw Cup|raw|0|0|4|0|0|0|110,160,279,161||0|0|0|-1|0|0", "Blue Cup|smackdown|1|0|4|0|0|0|123,275,103,165||0|0|0|-1|0|0") @{} @("raw day 84: 110 against 160", "smackdown day 88: 123 against 275", "Blue Cup. - \d+ beat \d+"))) { return }
    if (-not (Launch "contender" ($head + (Sim 5)) @("Shot|raw|0|0|4|0|1|0|160,161||0|0|0|-1|0|0") @{} @("the final, for the #1 contender's place", "won by (160|161)", "contender rows (160|161) "))) { return }
    if (-not (Launch "save1" ($head + (Sim 6) + $saveSteps) @("Keep|raw|0|0|4|0|0|0|110,160,279,161||0|0|0|-1|0|0") @{} @("Keep. - \d+ beat \d+"))) { return }
    if (-not (Test-Path "$ud\Saves\.universe\extra_tournaments.sav")) { Add-Content $summary "OFF PLAN: no copy written with the save" -Encoding utf8; return }
    Add-Content $summary ("sav head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.sav" | Where-Object { $_ -match '^save ' })) -Encoding utf8
    Remove-Item "$kit\ud2_old" -Recurse -Force -ErrorAction SilentlyContinue
    robocopy "$ud\Saves" "$kit\ud2_old" /E /XD .universe /NFL /NDL /NJH /NJS /NP | Out-Null
    if (-not (Launch "save2" ($head + (Sim 3) + (Sim 4) + @("wait 6000") + (Sim 5) + $saveSteps) @() @{} @("tournaments - 1 with this save", "won by \d+") -Keep)) { return }
    Add-Content $summary ("sav head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.sav" | Where-Object { $_ -match '^save ' }) + "  bak head: " + (Get-Content "$ud\Saves\.universe\extra_tournaments.bak" -ErrorAction SilentlyContinue | Where-Object { $_ -match '^save ' })) -Encoding utf8
    robocopy "$kit\ud2_old" "$ud\Saves" /E /NFL /NDL /NJH /NJS /NP | Out-Null   # (the older save file back; the tournaments' files stay as they are)
    [void](Launch "oldsave" @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where") @() @{} @("the copy kept from the save before") -Keep)
    Remove-Item "$kit\ud2_old", "$kit\shows_tmp" -Recurse -Force -ErrorAction SilentlyContinue
}
