# svrtest lan - two hidden dbg games in one LAN Player Match on this PC, then a lockstep check (svrtest.ps1 lan ...;
# docs/DEBUG_SUITE_PLAN.md 5). For us only: tools\dev is never packaged.
#
#   svrtest.ps1 lan --p1 EDGE --p2 KANE [--arena 1] [--rule 3C] [--attire 1,1] [--mods <folder>,...]
#                   [--pad1 <steps file>] [--pad2 <steps file>] [--clock 600,1200,1800] [--play 30s] [--name lan1] [--arg <game option>]
#                   [--games 3 [--p3 ..] [--pad3 <steps file>] [--picks3 <steps file>] [--join2-env NAME=VALUE] [--join2-arg <option>]] [--close] [--wait <s>]
#
# --fixture <dir>: the test server's accounts, the two players' user data and configs from a standing fixture
# (E:\SvR2011 Work\lan_fixture: srv\data, ud_host, ud_join, lan_host.toml, lan_join.toml - its README.md), copied
# fresh into <dir>\work for every run, instead of runs\ent_srv / runs\test_userdata_ent_* (gone since 25 Nov 2026).
#
# --games 3: a second joiner (join2: its own account EntUp2, user data lan_ud_join2, p2p port 367xx, address 127.0.0.3)
# joins after the first and picks two to the right; its dumps are compared with the host's too. --close: after the play
# the games close themselves (their window's close, as a player would) instead of being killed; the result has their exit
# codes and the game folder's new crash files.
#
# --drop <join2|join|host>,<match clock>[,kill|close|quit]: that game is gone at that clock (60 a second), as a player who drops out:
# kill (default) ends it by its PID - a crash, a lost connection -, close closes its window (the others hear nothing of it
# either), quit leaves by the pause menu (START, UP to QUIT MATCH, A, LEFT to YES, A) and the game runs on: a leave the others are
# told of (docs/ONLINE_VPS_PLAN.md 6.2; their logs: "connection 12" with SVR2011_TEST_DROP_LOG=1). The others play on to the end of
# --play and their dumps are compared up to there, so give --clock values well after it (the others stand still for up to
# p2p_drop_seconds, 8 s, first). The result has when it went.
# --drop join,load[,kill|close] --then-offline: gone while the online match loads (both logs have "an online match loads", builds from 29 Dec 2026
# on), before its start; the host's offline match is then all there is to judge.
#
# --rules <name>: the host's PORT RULES line for the session, by its name as the log has it ("BACKSTAGE ACCESS: SYM"), stepped to with RB.
# --then <name> (once or more): another match in the same two games after the one before - a new session, with that line (NONE: the row's first).
# Each match keeps its dumps as m<n>_* and has its own verdict in the result's matches; the chain stops behind a match that isn't clean.
# --then-invite: a second match as with --again, but the joiner presses nothing in the menus: from its lobby the host invites them by the online overlay
# (BACK + RB, the friend's row, A), the joiner takes the invite there while still where the first match left them, and the game walks to the session.
# In every further session's lobby both games' pictures are taken (lobby_<n>): what it shows of the PORT RULES.
# --then-offline-join: --then-offline, and after it the same for the joiner: both games can start another match.
# --then-offline: last, the host leaves ONLINE and plays an ordinary ONE ON ONE against the CPU, for --play seconds; a drop (--drop join,...) comes
# before it too, in place of the match's end.
#
# What it does: svrtest's private game folder (svrtest.ps1 prepare, the dbg exe); its own test server (a copy of
# runs\ent_srv's accounts, a free port 8460-8499) and private copies of the two test players' user data and
# configs; the host and the joiner on their own p2p ports (365xx / 366xx, never 36000; the joiner searches the
# host's through p2p_peers; no relay), both started straight in the ONLINE menu (dbg_boot=online), then the online
# menus as np_round.ps1 presses them: the host CREATE SESSION (entrances off), the joiner QUICK MATCH, both pick.
# The match's people / arena / rule are the asked-for ones on both games (SVR2011_TEST_MATCH / SVR2011_TEST_RULE:
# test_match.cpp drops the lobby's person records at the hand-off, match_types.cpp sets the rule online); other
# SVR2011_TEST_* the caller sets (e.g. SVR2011_TEST_BACKSTAGE_ROW) reach both games. Once the match runs: --pad1 / --pad2 (script_input.h steps, one a line) go to
# the host's / joiner's scripted pad (default: both move and strike every 3 s) for --play seconds. Both games dump
# their state at the same match clock values (--clock, 60 a second: dbg_state_clock) and the dumps are compared -
# people, last moves, current motions (character +212) and the body / root positions' exact bits (+304's,
# +288): lockstep games have the very same.
# Writes runs\svrtest\<stamp>_<name>\ (host\ and join\ dumps, host.log, join.log, server.log, result.json); stops
# both games and the server by their PIDs.
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest)
$env:SVR2011_AUDIO_MUTE = "1"  # (test games stay muted even if their command line is lost)
$ErrorActionPreference = "Stop"
$tools = Split-Path $PSScriptRoot -Parent
$port = Split-Path $tools -Parent
. (Join-Path $tools "test_guard.ps1")
. (Join-Path $PSScriptRoot "joiner_folder.ps1")

$o = @{ p = @{}; arena = ""; rule = ""; attire = ""; mods = "none"; pad1 = ""; pad2 = ""; clock = "600,1200,1800"; play = "30s"; name = "lan"; args = @(); picks1 = ""; picks2 = ""; hostenv = @(); hostargs = @(); joinargs = @(); joinenv = @(); session = ""; rumble = $false; joinexe = ""
       games = 2; pad3 = ""; picks3 = ""; join2env = @(); join2args = @(); close = $false; again = $false; invite = $false; rules = ""; then = @(); thenoffline = $false; thenofflinejoin = $false; joinrow = ""; offlinefirst = $false; wait = 0; fixture = ""; onlinewait = 15000; joinmods = ""; joinchange = @(); drop = ""; starttext = 'svr2011\] match starts' }
for ($i = 0; $i -lt $Rest.Count; $i++) {
    $a = $Rest[$i]; $v = if ($i + 1 -lt $Rest.Count) { $Rest[$i + 1] } else { "" }
    switch -regex ($a) {
        '^--p([1-6])$' { $o.p[[int]$Matches[1]] = $v; $i++; continue }
        '^--join-env$' { $o.joinenv += $v; $i++; continue }  # (NAME=VALUE in the joiner's environment only, e.g. SVR2011_TEST_SLOT_SWAP)
        '^--host-env$' { $o.hostenv += $v; $i++; continue }  # (the host's only: each behind its own NAT box router)
        '^--host-arg$' { $o.hostargs += $v; $i++; continue }  # (a game option for one game, after the others: it wins)
        '^--join-arg$' { $o.joinargs += $v; $i++; continue }
        '^--join-exe$' { $o.joinexe = $v; $i++; continue }  # (another build's svr2011_dbg.exe for the joiner: a mixed-version pair; it runs in the same game folder)
        '^--join2-env$' { $o.join2env += $v; $i++; continue }  # (the second joiner's environment only: --games 3)
        '^--join2-arg$' { $o.join2args += $v; $i++; continue }
        '^--games$' { $o.games = [int]$v; $i++; continue }  # (3: a second joiner, join2)
        '^--fixture$' { $o.fixture = $v; $i++; continue }  # (the standing LAN fixture: see the top)
        # (--join-online <steps file>: the joiner's steps right after its ONLINE page opens, before the wait and the
        # menus - e.g. "until <log text>" then "shot <name>" for what entering ONLINE shows: report c5e5d1)
        # (--join-mods <folder>,... | none: the joiner's own mods instead of --mods, in a game folder of its own beside the
        # host's, joiner_folder.ps1; --join-change <file below Mods, e.g. Backstage\x\rows\y\arena.pac>: one byte more in the
        # joiner's copy of it - without --join-mods its mods are the host's)
        '^--join-mods$' { $o.joinmods = $v; $i++; continue }
        '^--join-change$' { $o.joinchange += $v; $i++; continue }
        '^--join-online$' { $o.joinonline = $v; $i++; continue }
        # (--join-row "ONE ON ONE|EXTREME RULES|...": before it joins, that way under PLAY to the select screen and back out again)
        '^--join-row$' { $o.joinrow = $v; $i++; continue }
        # (--exe <path to a svr2011_dbg.exe>: both games from another build - e.g. a copy in a kit; its DLLs beside it)
        '^--exe$' { $o.exe = $v; $i++; continue }
        # (--start-text <regex>: the host log line that marks a match started, counted for --again's second; default
        # "match starts" - online with entrances it never comes: e.g. "match: rule 4B", logged after the entrances)
        '^--start-text$' { $o.starttext = $v; $i++; continue }
        '^--close$' { $o.close = $true; continue }  # (the games close themselves after the play: exit codes and crash files in the result)
        '^--drop$' { $o.drop = $v; $i++; continue }  # (see the top)
        '^--again$' { $o.again = $true; continue }
        '^--then-invite$' { $o.again = $true; $o.invite = $true; continue }  # (see the top)
        '^--rules$' { $o.rules = $v; $i++; continue }  # (see the top)
        '^--then$' { $o.then += $v; $i++; continue }
        # (--away-join <port>: the joiner is another device - a phone, by adb reverse on this PC's 127.0.0.1:<port>, the test server's. It is started and
        # driven by whoever has it, once this says READY; its picks and presses too. No dumps compared here: SVR2011_TEST_STEP_LOG on both)
        '^--away-join$' { $o.away = [int]$v; $i++; continue }
        '^--then-offline$' { $o.thenoffline = $true; continue }
        '^--then-offline-join$' { $o.thenoffline = $o.thenofflinejoin = $true; continue }
        # (--offline-first: the host alone - an offline match to its end (SVR2011_TEST_LOSE), back to the menus, then ONLINE > CREATE SESSION; no joiner)
        '^--offline-first$' { $o.offlinefirst = $true; continue }
        # (--wait <seconds>: how long the picks may take to start the match (default 180) and, with --again, the first
        # match to end (default 240) - for long match types; as svrtest.ps1's --wait)
        '^--wait$' { if ($v -notmatch '^\d+$' -or [int]$v -lt 1) { throw "svrtest lan: --wait <seconds> (a whole number, 1 or more)" }; $o.wait = [int]$v; $i++; continue }  # (after the first match ends - the caller's SVR2011_TEST_LOSE ends it - both pick again and play a second one)
        # (--online-wait <ms>: after the ONLINE page opens, default 15000; a user data with DLC has its save loaded, and the
        # game then uploads its Paint Tool data and saves first: 45000)
        '^--online-wait$' { $o.onlinewait = [int]$v; $i++; continue }
        '^--rumble$' { $o.rumble = $true; continue }  # (ONLINE's ROYAL RUMBLE row instead of MATCH, both games)
        '^--arg$' { $o.args += $v; $i++; continue }  # (a game option for both games, e.g. --arg --big_roster=true)
        '^--(arena|rule|attire|mods|pad1|pad2|pad3|clock|play|name|picks1|picks2|picks3|session|ports|slot)$' { $o[$Matches[1]] = $v; $i++; continue }
        default { throw "svrtest lan: unknown option $a" }
    }
}
function Seconds([string]$t) {
    if ($t -match '^(\d+(\.\d+)?)ms$') { return [double]$Matches[1] / 1000 }
    if ($t -match '^(\d+(\.\d+)?)s?$') { return [double]$Matches[1] }
    throw "svrtest lan: a time is 5s, 1500ms or a number, not $t"
}
$people = @(1..6 | Where-Object { $o.p[$_] } | ForEach-Object { $o.p[$_] })
# (--p1 none: no people set - the lobby's own picks play, e.g. made by --picks1 / --picks2 step files that replace the
# default A presses)
$lobbyPicks = $o.p[1] -eq "none"
if ($o.games -lt 2 -or $o.games -gt 3) { throw "svrtest lan: --games is 2 or 3" }
$sides = @("host", "join") + @(if ($o.games -ge 3) { "join2" })
$joiners = @($sides | Where-Object { $_ -ne "host" })
if ($o.away -and ($o.games -ge 3 -or $o.joinmods -or $o.joinchange -or $o.joinexe -or $o.drop -or $o.then.Count -or $o.again)) { throw "svrtest lan: --away-join is one match with one other device" }
$drop = $null
if ($o.drop) {
    if ($o.drop -notmatch '^(host|join2?),(\d+|load)(,(kill|close|quit))?$' -or $Matches[1] -notin $sides) { throw "svrtest lan: --drop <$($sides -join '|')>,<match clock|load>[,kill|close|quit]" }
    $drop = @{ side = $Matches[1]; load = $Matches[2] -eq "load"; clock = $(if ($Matches[2] -eq "load") { 0 } else { [int]$Matches[2] }); how = $(if ($Matches[4]) { $Matches[4] } else { "kill" }); done = $null }
    if ($o.again -or $o.then.Count) { throw "svrtest lan: --drop and --again / --then don't go together" }
    if ($o.thenoffline -and $drop.side -eq "host") { throw "svrtest lan: --then-offline is the host's: drop the joiner" }
    if ($drop.load -and (-not $o.thenoffline -or $drop.how -eq "quit" -or $sides.Count -gt 2)) { throw "svrtest lan: --drop join,load goes with --then-offline, two games, and not with quit" }
    # (the drop waits for this clock's dump)
    if (-not $drop.load -and [string]$drop.clock -notin ($o.clock -split ',')) { $o.clock = (@($o.clock -split ',' | Where-Object { $_ } | ForEach-Object { [int]$_ }) + $drop.clock | Sort-Object) -join ',' }
}
if (-not $lobbyPicks -and $people.Count -lt 2) { throw "svrtest lan: --p1 and --p2 at least (or --p1 none)" }

# ---- guards: the player's game, room for two test games (test_guard's limit, all chats)
Assert-NoPlayerGame -Games $(if ($o.away) { 1 } else { $sides.Count })

# ---- the game folder (svrtest's, the dbg exe)
$slotArgs = @(if ($o.slot) { "--slot", $o.slot })  # (--slot <n>: svrtest's game folder of that slot)
$prep = @(& (Join-Path $PSScriptRoot "svrtest.ps1") prepare --exe $(if ($o.exe) { $o.exe } else { "dbg" }) --mods $o.mods @slotArgs)
$game = [string]$prep[-1]
$exe = Join-Path $game $(if ($o.exe) { Split-Path $o.exe -Leaf } else { "svr2011_dbg.exe" })
if (-not (Test-Path $exe)) { throw "svrtest lan: no $exe" }
$joinGame = $game
if ($o.joinmods -or $o.joinchange) {
    if ($o.joinexe) { throw "svrtest lan: --join-mods / --join-change and --join-exe don't go together" }
    $joinGame = New-SvrJoinFolder $game
    $prep = @(& (Join-Path $PSScriptRoot "svrtest.ps1") prepare --exe $(if ($o.exe) { $o.exe } else { "dbg" }) --mods $(if ($o.joinmods) { $o.joinmods } else { $o.mods }) --slot "$($o.slot)_join")
    if ([string]$prep[-1] -ne $joinGame) { throw "svrtest lan: the joiner's folder is $($prep[-1]), not $joinGame" }
    foreach ($f in $o.joinchange) { Edit-SvrJoinFile $joinGame $f }
}
$join2Game = $game
if ($o.games -ge 3 -and $joinGame -ne $game) {  # (the second joiner's own too: two games in one folder put their arenas into the same place)
    $join2Game = New-SvrJoinFolder $game "${game}2_join"
    $prep = @(& (Join-Path $PSScriptRoot "svrtest.ps1") prepare --exe $(if ($o.exe) { $o.exe } else { "dbg" }) --mods $(if ($o.joinmods) { $o.joinmods } else { $o.mods }) --slot "$($o.slot)2_join")
    if ([string]$prep[-1] -ne $join2Game) { throw "svrtest lan: the second joiner's folder is $($prep[-1]), not $join2Game" }
}

# (SVRTEST_ROOT: another folder for the game folders and the results, e.g. on another drive; its path must hold \port\runs\ - test_guard.ps1 knows a test game by it)
if ($env:SVRTEST_ROOT -and $env:SVRTEST_ROOT -notlike "*\port\runs\*") { throw "SVRTEST_ROOT must be a folder below some \port\runs\" }
$root = if ($env:SVRTEST_ROOT) { $env:SVRTEST_ROOT } else { Join-Path $port "runs\svrtest" }
# (the private copies' folder: runs\svrtest, or a fixture's work\ - fresh copies of the fixture each run)
$kit = if ($o.fixture -and $env:SVRTEST_ROOT) { Join-Path $root "work" } elseif ($o.fixture) { Join-Path $o.fixture "work" } else { $root }
$out = Join-Path $root ("{0}_{1}" -f (Get-Date -Format "yyyyMMdd-HHmmss"), $o.name)
New-Item -ItemType Directory -Force (@($out) + @($sides | ForEach-Object { Join-Path $out $_ })) | Out-Null

# ---- private copies: the server's accounts, the two players' user data, their configs
function Mirror([string]$from, [string]$to) {
    if (Test-Path $to) { return }
    robocopy $from $to /E /NFL /NDL /NJH /NJS /NP /R:1 /W:1 | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "svrtest lan: copying $from failed" }
}
# (the sources: this checkout's runs, or the main checkout's - a worktree's runs may not have them)
$src = @((Join-Path $port "runs"), "D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\port\runs") | Where-Object { Test-Path (Join-Path $_ "ent_srv\data") } | Select-Object -Last 1
if ($o.fixture) {
    $src = $null
    foreach ($need in "srv\data", "ud_host", "ud_join", "lan_host.toml", "lan_join.toml") {
        if (-not (Test-Path (Join-Path $o.fixture $need))) { throw "svrtest lan: the fixture $($o.fixture) has no $need (its README.md)" }
    }
    foreach ($pair in @(@("srv\data", "lan_srv\data"), @("ud_host", "lan_ud_host"), @("ud_join", "lan_ud_join"))) {
        # (game_files_check.txt kept from the last run: without it the game hashes every game file again at start,
        # about a minute, and turns ONLINE off meanwhile - "Checking your game files" - so the menus' presses miss)
        robocopy (Join-Path $o.fixture $pair[0]) (Join-Path $kit $pair[1]) /MIR /XF game_files_check.txt /NFL /NDL /NJH /NJS /NP /R:1 /W:1 | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "svrtest lan: copying the fixture's $($pair[0]) failed" }
        # (no work\ copy yet: the fixture's own, so the first run isn't lost to the hashing)
        $check = Join-Path $o.fixture "$($pair[0])\game_files_check.txt"; $mine = Join-Path $kit "$($pair[1])\game_files_check.txt"
        if ((Test-Path $check) -and -not (Test-Path $mine)) { Copy-Item $check $mine }
    }
    if (Test-Path (Join-Path $kit "lan_ud_join2")) { Remove-Item -LiteralPath (Join-Path $kit "lan_ud_join2") -Recurse -Force }
}
# (the copies already made by an earlier run are enough: the sources may be gone)
if (-not $src -and -not ((Test-Path (Join-Path $kit "lan_srv\data")) -and (Test-Path (Join-Path $kit "lan_ud_host")) -and (Test-Path (Join-Path $kit "lan_ud_join")))) { throw "svrtest lan: no runs\ent_srv\data (the test server's accounts) to copy - pass --fixture <dir> (E:\SvR2011 Work\lan_fixture)" }
if ($src) { Mirror (Join-Path $src "ent_srv\data") (Join-Path $kit "lan_srv\data") }
if ($o.games -ge 3) {  # (the second joiner's token: see its config below)
    $sqlite = "import sqlite3,hashlib,time;c=sqlite3.connect(r'$(Join-Path $kit 'lan_srv\data\community.db')');k=hashlib.sha256(b'rt224join2_RingKing_token_0123456789abcdefghijk').hexdigest();c.execute('DELETE FROM sessions WHERE token=?',(k,));c.execute('INSERT INTO sessions VALUES (?,?,?,?,?)',(k,5,time.time(),time.time(),'127.0.0.1'));c.commit()"
    & "C:\Users\Ranger\AppData\Local\Programs\Python\Python311\python.exe" -c $sqlite
}
if ($src) { Mirror (Join-Path $src "test_userdata_ent_down") (Join-Path $kit "lan_ud_host") }
if ($src) { Mirror (Join-Path $src "test_userdata_ent_up") (Join-Path $kit "lan_ud_join") }
if ($o.games -ge 3) { Mirror (Join-Path $kit "lan_ud_join") (Join-Path $kit "lan_ud_join2") }  # (the joiner's copy: the main checkout's source may be gone)
# (--p1 / --p2: test_match.cpp drops the lobby's person records, so each game builds the people from its own save - with
# different saves other moves and attributes, and a false "match out of step" from the first check: 22 Dec 2026)
$warning = ""
if (-not $lobbyPicks) {
    $saves = @($sides | ForEach-Object { $f = Join-Path $kit "lan_ud_$_\Saves\SaveData.dat"; if (Test-Path $f) { (Get-FileHash $f -Algorithm MD5).Hash } else { "none" } })
    if (@($saves | Select-Object -Unique).Count -gt 1) {
        $warning = "--p1 / --p2 but the saves differ: each game builds these people from its own save, expect out of step (use --p1 none, or the same save for all)"
        Write-Host "svrtest lan: WARNING - $warning"
    }
}
$listen = @(Get-NetTCPConnection -State Listen -ErrorAction SilentlyContinue | ForEach-Object { $_.LocalPort })
$spFrom = if ($env:SVRTEST_SERVER_PORT_FROM) { [int]$env:SVRTEST_SERVER_PORT_FROM } else { 8460 }  # (a chat's own range: its first port, 40 ports from it)
$sp = $spFrom..($spFrom + 39) | Where-Object { $_ -notin $listen } | Select-Object -Last 1
if ($o.away) { $sp = $o.away; if ($sp -in $listen) { throw "svrtest lan: port $sp is in use" } }
$udp = @(Get-NetUDPEndpoint -ErrorAction SilentlyContinue | ForEach-Object { $_.LocalPort })
$hp = 36540, 36560, 36580 | Where-Object { $_ -notin $udp } | Select-Object -Last 1
$jp = 36640, 36660, 36680 | Where-Object { $_ -notin $udp } | Select-Object -Last 1
$j2p = 36740, 36760, 36780 | Where-Object { $_ -notin $udp } | Select-Object -Last 1
if (-not $sp -or -not $hp -or -not $jp -or ($o.games -ge 3 -and -not $j2p)) { throw "svrtest lan: no free server / p2p port" }
foreach ($side in @(@{ n = "host"; from = "test_config_ent_down.toml" }, @{ n = "join"; from = "test_config_ent_up_p2.toml" }, @{ n = "join2"; from = "test_config_ent_up_p2.toml" })) {
    if ($side.n -eq "join2" -and $o.games -lt 3) { continue }
    # (no sources: an earlier run's config of this side - the first joiner's for join2 - with this run's server)
    $from = if ($o.fixture) { Join-Path $o.fixture $(if ($side.n -eq "join2") { "lan_join.toml" } else { "lan_$($side.n).toml" }) } elseif ($src) { Join-Path $src $side.from } elseif ($side.n -eq "join2") { Join-Path $kit "lan_join.toml" } else { Join-Path $kit "lan_$($side.n).toml" }
    if (-not (Test-Path $from)) { throw "svrtest lan: no $from (the test player's config) to start from" }
    $t = (Get-Content $from -Raw) -replace '(?m)^online_server = .*$', "online_server = `"http://127.0.0.1:$sp`"" `
         -replace '(?m)^p2p_(port|address|peers) = .*\r?\n', ''
    # (the second joiner: its own account on the test server - open accounts take any token - and its own xuid)
    if ($side.n -eq "join2") {
        # (RingKing, account 5 / profile 100005 of the test server's accounts; its token: a sessions row the test adds -
        # sha256 of the token, account 5 - when it is missing; an unknown token gets no config answer and online goes off)
        $t = $t -replace '(?m)^online_name = .*$', 'online_name = "RingKing"' -replace '(?m)^online_token = .*$', 'online_token = "rt224join2_RingKing_token_0123456789abcdefghijk"' `
               -replace '(?m)^online_xuid = .*$', 'online_xuid = "0009000100000005"'
    }
    [IO.File]::WriteAllText((Join-Path $kit "lan_$($side.n).toml"), $t)  # (no BOM)
}

# ---- the test server
$py = "C:\Users\Ranger\AppData\Local\Programs\Python\Python311\python.exe"
$srv = Start-Process $py -ArgumentList "`"$port\server\server.py`" --test-open-accounts --host 127.0.0.1 --port $sp --data `"$(Join-Path $kit 'lan_srv\data')`" --log `"$out\server.log`"" -PassThru -WindowStyle Hidden
$procs = @{}
$timings = [ordered]@{}; $ok = $true; $why = ""
$t0 = Get-Date
function Since { [math]::Round(((Get-Date) - $t0).TotalSeconds, 1) }
function LogHas([string]$side, [string]$pattern) { (Test-Path (Join-Path $out "$side.log")) -and [bool](Select-String -Path (Join-Path $out "$side.log") -Pattern $pattern -ErrorAction SilentlyContinue) }
function Wait-Log([string]$side, [string]$pattern, [double]$secs) {
    $until = (Get-Date).AddSeconds($secs)
    while ((Get-Date) -lt $until -and -not $procs[$side].HasExited) { if (LogHas $side $pattern) { return $true }; Start-Sleep -Milliseconds 500 }
    return (LogHas $side $pattern)
}
function Wait-LogN([string]$side, [string]$pattern, [int]$n, [double]$secs) {  # (the pattern seen $n times)
    $until = (Get-Date).AddSeconds($secs)
    $f = Join-Path $out "$side.log"
    while ((Get-Date) -lt $until -and -not $procs[$side].HasExited) {
        if ((Test-Path $f) -and @(Select-String -Path $f -Pattern $pattern -ErrorAction SilentlyContinue).Count -ge $n) { return $true }
        Start-Sleep -Milliseconds 500
    }
    return ((Test-Path $f) -and @(Select-String -Path $f -Pattern $pattern -ErrorAction SilentlyContinue).Count -ge $n)
}
function In([string]$side, [string[]]$steps) {  # (the game reads the file now and then: a clash throws "Stream was not readable" - tried again)
    for ($k = 0; $k -lt 10; $k++) { try { Add-Content (Join-Path $out "$side.input.txt") ($steps -join "`n") -ErrorAction Stop; return } catch { Start-Sleep -Milliseconds 150 } }
    Add-Content (Join-Path $out "$side.input.txt") ($steps -join "`n")
}
function AnyExited { @($procs.Keys | Where-Object { $procs[$_] -and $procs[$_].HasExited -and -not ($drop -and $drop.done -and $drop.side -eq $_) }).Count -gt 0 }
function Drop-Side {  # (--drop: once that side's dump of the clock is there)
    if (-not $drop -or $drop.done) { return }
    if ($drop.load) { if (-not (LogHas "host" "an online match loads \(for") -or -not (LogHas $drop.side "an online match loads \(for")) { return } }
    else {
        $dump = Get-Item (Join-Path $out ("{0}\state_clock_{1:D6}.json" -f $drop.side, $drop.clock)) -ErrorAction SilentlyContinue
        if (-not $dump -or ((Get-Date) - $dump.LastWriteTime).TotalMilliseconds -lt 200) { return }  # (written whole first)
    }
    $p = $procs[$drop.side]
    if ($p.HasExited) { return }  # (gone by itself: AnyExited says so)
    $drop.done = (Get-Date).ToString("HH:mm:ss.fff")
    if ($drop.how -eq "quit") {  # (the online match runs on behind the pause menu; the game itself ends with the round)
        In $drop.side @("wait 500", "press START 150", "wait 1500", "press UP 150", "wait 700", "press A 150", "wait 1500", "press LEFT 150", "wait 700", "press A 150")
        $timings.dropped_s = Since
        return
    }
    if ($drop.how -eq "close") { if (-not (Close-GameWindows $p.Id)) { throw "--drop: $($drop.side) has no window to close" } }
    else { Stop-Process -Id $p.Id -Force }
    if (-not $p.WaitForExit(40000)) { throw "--drop: $($drop.side) still runs 40 s after its window's close" }
    $drop.gone = $p.ExitTime.ToString("HH:mm:ss.fff"); $drop.exit = $p.ExitCode
    $timings.dropped_s = Since
}
# (--close: WM_CLOSE to every top-level window of the game - a test game's window is never shown (SVR2011_WINDOW_HIDDEN),
# so .NET's CloseMainWindow finds none; the game's own quit path runs, as a player's click on the close box)
Add-Type -Namespace SvrTest -Name Win32 -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc cb, IntPtr lp);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
public delegate bool EnumWindowsProc(IntPtr h, IntPtr lp);
public static int CloseAll(uint pid) {
    int n = 0;
    EnumWindows((h, lp) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid) { PostMessage(h, 0x0010, IntPtr.Zero, IntPtr.Zero); n++; } return true; }, IntPtr.Zero);
    return n;
}
'@
function Close-GameWindows([int]$procId) { [SvrTest.Win32]::CloseAll([uint32]$procId) }
function Start-Side([string]$side, [string[]]$extra) {
    $inputFile = Join-Path $out "$side.input.txt"
    Set-Content $inputFile "" -NoNewline
    $env:SVR2011_CONFIG = Join-Path $kit "lan_$side.toml"
    $env:SVR2011_USER_DATA = Join-Path $kit "lan_ud_$side"
    $env:SVR2011_INPUT_FILE = $inputFile
    $env:SVR2011_MUSIC = Join-Path $root "music"; $env:SVR2011_MOVIES = Join-Path $root "movies"
    $env:SDL_WINDOW_ACTIVATE_WHEN_SHOWN = "0"; $env:SDL_WINDOW_ACTIVATE_WHEN_RAISED = "0"
    $env:SVR2011_NATIVE_WINDOW_POS = "-2600,0"
    $spec = "people=$($people -join ',') arena=$(if ($o.arena) { $o.arena } else { 1 })"
    if ($o.attire) { $spec += " attires=$($o.attire)" }
    if ($o.ports) { $spec += " ports=$($o.ports)" }  # (--ports 9,9,-1: per person the pad, -1 the CPU, 9 as the lobby has him)
    $env:SVR2011_TEST_MATCH = if ($lobbyPicks) { $null } else { $spec }
    $env:SVR2011_TEST_RULE = if ($o.rule) { $(if ($o.rule -match '^\d+$' -and $o.rule.Length -lt 3) { "{0:X2}" -f [int]$o.rule } else { $o.rule -replace '^0x', '' }) } else { $null }
    $gameArgs = @("--log_file=`"$(Join-Path $out "$side.log")`"", "--log_level=info", "--audio_mute=true", "--fullscreen=false",
              "--mnk_mode=false", "--p2p_port_mapping=false", "--p2p_relay=false", "--dbg_boot=online",
              "--dbg_state_clock=$($o.clock)", "--dbg_out=`"$(Join-Path $out $side)`"") + $o.args + $extra + @(switch ($side) { "join" { $o.joinargs } "join2" { $o.join2args } default { $o.hostargs } })
    # (each option once, the last one asked for: the game ignores its whole command line when a text option comes twice)
    $last = @{}; foreach ($a in $gameArgs) { $last[($a -split '=', 2)[0]] = $a }
    $gameArgs = @($gameArgs | Where-Object { $last[($_ -split '=', 2)[0]] -ceq $_ })
    $sideGame = switch ($side) { "join" { $joinGame } "join2" { $join2Game } default { $game } }
    Use-SvrTestServer -GameDir $sideGame -GameArgs $gameArgs | Out-Null
    $sideEnv = @(switch ($side) { "join" { $o.joinenv } "join2" { $o.join2env } default { $o.hostenv } })
    foreach ($e in $sideEnv) { $k, $val = $e -split "=", 2; [Environment]::SetEnvironmentVariable($k, $val, "Process") }
    $sideExe = if ($side -eq "join" -and $o.joinexe) { $o.joinexe } else { Join-Path $sideGame (Split-Path $exe -Leaf) }
    # (SVRTEST_GAMES_MAX=<n>: so many svr2011 games at once on this PC, everybody's: the host waits until there is room for the guest too - by their exact names, the Mod Maker is no game; SVRTEST_FREE_GB=<n>: and so much memory)
    if ($env:SVRTEST_GAMES_MAX) {
        $room = [int]$env:SVRTEST_GAMES_MAX - $(if ($side -eq "host" -and -not $o.away) { 2 } else { 1 }); $told = $false
        while ($true) {
            $up = @(Get-Process -Name "svr2011", "svr2011_dbg" -ErrorAction SilentlyContinue).Count; $os = Get-CimInstance Win32_OperatingSystem; $gb = [Math]::Min($os.FreePhysicalMemory, $os.FreeVirtualMemory) / 1MB
            if ($up -le $room -and $gb -ge [double]"0$($env:SVRTEST_FREE_GB)") { break }
            if (-not $told) { Write-Host "svrtest lan: $side waits - $up games up, $([Math]::Round($gb, 1)) GB free"; $told = $true }
            Start-Sleep 3
        }
    }
    $procs[$side] = Start-Process $sideExe -WorkingDirectory $sideGame -ArgumentList $gameArgs -PassThru -WindowStyle Minimized
    foreach ($e in $sideEnv) { [Environment]::SetEnvironmentVariable(($e -split "=", 2)[0], $null, "Process") }
    Set-SvrTestPriority $procs[$side]
    foreach ($v in "SVR2011_TEST_MATCH", "SVR2011_TEST_RULE", "SVR2011_INPUT_FILE", "SVR2011_CONFIG", "SVR2011_USER_DATA") { [Environment]::SetEnvironmentVariable($v, $null, "Process") }
}
$online = "SVRDBG: boot: page online open"
function Send-Picks([int]$nth) {
    # picks: the host 1P, the joiner 2P (its cursor one to the right); A on both until the match starts
    if ($o.picks1) { In "host" @(Get-Content $o.picks1) } else { In "host" @("press A 200", "wait 4000", "press A 200", "wait 3000", "press A 200", "wait 3000", "press A 200") }
    if ($o.picks2) { In "join" @(Get-Content $o.picks2) } else { In "join" @("press RIGHT 200", "wait 2000", "press A 200", "wait 4000", "press RIGHT 200", "wait 1500", "press A 200", "wait 3000", "press A 200", "wait 3000", "press A 200") }
    # (the second joiner 3P: its cursor two to the right)
    if ($o.games -ge 3) {
        if ($o.picks3) { In "join2" @(Get-Content $o.picks3) }
        else { In "join2" @("press RIGHT 200", "wait 1500", "press RIGHT 200", "wait 2000", "press A 200", "wait 4000", "press RIGHT 200", "wait 1500", "press RIGHT 200", "wait 1500", "press A 200", "wait 3000", "press A 200", "wait 3000", "press A 200") }
    }
    $until = (Get-Date).AddSeconds($(if ($o.wait) { $o.wait } else { 180 }))
    while ((Get-Date) -lt $until -and -not (Wait-LogN "host" $o.starttext $nth 0.1)) {
        if (AnyExited) { throw "a game exited before the match" }
        if (-not $o.picks1) { In "host" @("press A 200") }; if (-not $o.picks2) { In "join" @("press A 200") }
        if ($o.games -ge 3 -and -not $o.picks3) { In "join2" @("press A 200") }
        if ($drop -and $drop.load) { for ($k = 0; $k -lt 16 -and -not $drop.done; $k++) { Drop-Side; Start-Sleep -Milliseconds 250 }; if ($drop.done) { return } } else { Start-Sleep 4 }
    }
    if (-not (Wait-LogN "host" $o.starttext $nth 0.1)) {
        foreach ($s in "host", "join") { In $s @("shot stall_$nth") }; Start-Sleep 8  # (where both games stand: the logs alone don't say)
        throw "no match started ($nth)"
    }
}
function Play-Match([int]$nth = 1) {
    # the match: each side's pad
    $play = Seconds $o.play
    if ($o.pad1) { In "host" @(Get-Content $o.pad1) }
    if ($o.pad2) { In "join" @(Get-Content $o.pad2) }
    if ($o.games -ge 3 -and $o.pad3) { In "join2" @(Get-Content $o.pad3) }
    $until = (Get-Date).AddSeconds($play)
    while ((Get-Date) -lt $until) {
        if (AnyExited) { $script:ok = $false; $script:why = "a game exited in the match"; break }
        # (a chain: the presses stop with the match - in the menus they would go astray)
        if (($o.then.Count -or $o.thenoffline) -and (Wait-LogN "host" "p2p: lockstep off" $nth 0.1)) { break }
        $gone = if ($drop -and $drop.done) { $drop.side } else { "" }
        if (-not $o.pad1 -and $gone -ne "host") { In "host" @("press LEFT 500", "press X 150") }
        if (-not $o.pad2 -and $gone -ne "join") { In "join" @("press RIGHT 500", "press A 150") }
        if ($o.games -ge 3 -and -not $o.pad3 -and $gone -ne "join2") { In "join2" @("press UP 500", "press X 150") }
        if ($drop -and -not $drop.done) { for ($k = 0; $k -lt 12; $k++) { Drop-Side; Start-Sleep -Milliseconds 250 } } else { Start-Sleep 3 }
    }
}
function Make-Session([int]$nth, [string]$rules) {  # CREATE SESSION is open: its PORT RULES line, its settings, CONTINUE
    if ($rules) {
        if (-not (Wait-LogN "host" "online rules: the PORT RULES row shown" $nth ([Math]::Max(300, $o.wait)))) { throw "no PORT RULES row ($nth)" }
        Start-Sleep 2  # (the row starts at NONE each time and says so)
        for ($k = 0; ; $k++) {
            $now = [string](Select-String -Path (Join-Path $out "host.log") -Pattern "online rules: PORT RULES (.*) \([0-9A-F]{8}\) for rule" | Select-Object -Last 1 | ForEach-Object { $_.Matches[0].Groups[1].Value })
            if ($now -eq $rules) { break }
            if ($k -ge 70) { throw "PORT RULES never came to '$rules' (now '$now')" }
            # (the pad's steps are a queue: the page's own waits may still be before this press. The next look only once it was pressed, or the row
            # runs past the line - the chain's second match, 29 Dec 2026)
            $f = Join-Path $out "host.log"
            $pressed = @(Select-String -Path $f -Pattern "script input: press RB" -ErrorAction SilentlyContinue).Count
            $lines = @(Select-String -Path $f -Pattern "online rules: PORT RULES " -ErrorAction SilentlyContinue).Count
            In "host" @("press RB 150", "wait 500")
            if (-not (Wait-LogN "host" "script input: press RB" ($pressed + 1) 60)) { throw "the press for the PORT RULES row never came" }
            # (nor before the row has taken it: a page just opened takes its presses only after some 10 s, all of them one after the other - 29 Dec, A1
            # and TRIAL went past their lines)
            $null = Wait-LogN "host" "online rules: PORT RULES " ($lines + 1) 25
            Start-Sleep -Milliseconds 300
        }
    }
    if ($rules -or $o.session) { In "host" @("shot session_$nth", "wait 500") }  # (the page as it is set by then)
    if ($o.session) { In "host" @(Get-Content $o.session) }
    else { In "host" @("press DOWN 200", "wait 900", "press DOWN 200", "wait 900", "press DOWN 200", "wait 900", "press RIGHT 200", "wait 1200",
                       "press DOWN 200", "wait 900", "press DOWN 200", "wait 900", "press A 200") }
}
$matches_done = @(); $chain = ""
function End-Match([int]$n) {  # match $n is over: its dumps kept as m<n>_*, its verdict; $ok false when the chain must stop here
    if (-not $drop) {
        if (-not (Wait-LogN "host" "p2p: lockstep off" $n $endWait)) { throw "match $n didn't end within $endWait s (--wait)" }
        $timings["ended$(if ($n -gt 1) { $n })_s"] = Since
        Start-Sleep 20
    }
    foreach ($side in $sides) { Get-ChildItem (Join-Path $out $side) -Filter "state_clock_*.json" -ErrorAction SilentlyContinue | Rename-Item -NewName { "m$($n)_" + $_.Name } }
    $c = @(Compare-Dumps "m$($n)_")
    $step = @($sides | Where-Object { LogHas $_ "online: .*out of step" })
    $clean = $c.Count -and -not @($c | Where-Object { $_.same -ne $true }).Count -and -not $step.Count
    $script:matches_done += [ordered]@{ match = $n; clean = [bool]$clean; out_of_step = $step; lockstep = $c }
    if (-not $clean) { $script:ok = $false; $script:why = "match $n isn't clean: the chain ends here"; $script:chain = $why }
}
function To-MainMenu([string]$shot, [int]$tries, [string]$side = "host") {  # the host: B back until the main menu is made anew
    $f = Join-Path $out "$side.log"
    $lines = { param($p) @(Select-String -Path $f -Pattern $p -ErrorAction SilentlyContinue) }
    # (the main menu is made anew behind ONLINE and reads its table: one more of these lines; "where" can't tell, it names the old menu's group
    # while a page is over it)
    $table = "match types: NORMAL MATCH submenu with"
    $had = (& $lines $table).Count
    for ($k = 1; $k -le $tries -and (& $lines $table).Count -le $had; $k++) {
        # (B back; every fourth time A: a box that asks whether to leave)
        In $side @("shot ${shot}_$k", $(if ($k % 4) { "press B 200" } else { "press A 200" }), "wait 3000"); Start-Sleep 6
    }
    if ((& $lines $table).Count -le $had) { throw "$side never got to the main menu (its shots ${shot}_*)" }
    Start-Sleep 6
}
function Pick-Row([string]$side, [string]$row) {  # one game: out of ONLINE, that way under PLAY to the select screen, back out, ONLINE again - nothing played
    $f = Join-Path $out "$side.log"
    # (the "until" step names the same text as soon as it is queued: only the game's own line counts, right behind the thread's bracket; then the page loads - STG, 30 Dec)
    if (-not (Wait-Log $side ("\] " + [regex]::Escape($online)) ([Math]::Max(300, $o.wait)))) { throw "$side never got to the menus" }
    Start-Sleep ([int]([Math]::Max(14000, [int]$o.onlinewait) / 1000))
    To-MainMenu "row" 14 $side
    # (B out of ONLINE ends in the practice ring - "Press START button for Main Menu" - with the menus' tables made already: "title" presses START until the main menu is open)
    In $side (@("title", "wait 2000", "menu PLAY") + @($row -split '\|' | ForEach-Object { "menu $_" }) + @("wait 2500", "shot row_list", "press A 200", "wait 7000", "shot row_select"))
    if (-not (Wait-Log $side "script shot 'row_select'" 180)) { throw "$side never opened $row (its shots row_*)" }
    Start-Sleep 3
    for ($k = 1; $k -le 12; $k++) {
        In $side @("press B 200", "wait 3000", "where", "shot row_back_$k"); Start-Sleep 6
        $at = @(Select-String -Path $f -Pattern "script input: where: (.*)$" -ErrorAction SilentlyContinue)
        if ($at.Count -and $at[-1].Matches[0].Groups[1].Value -match "^group 1 ") { break }
    }
    if ($k -gt 12) { throw "$side never got back from the row (its shots row_back_*)" }
    In $side @("menu ONLINE")
}
function Play-Offline([string]$side = "host") {  # one game alone: out of ONLINE by B, PLAY, ONE ON ONE, NORMAL MATCH, A to the match
    $f = Join-Path $out "$side.log"
    $lines = { param($p) @(Select-String -Path $f -Pattern $p -ErrorAction SilentlyContinue) }
    To-MainMenu "offline" 14 $side
    In $side @("shot offline_menu", "where")
    $timings["offline_menu_$(if ($side -ne "host") { "${side}_" })s"] = Since
    $had = (& $lines "\] match: rule").Count
    In $side @("menu PLAY", "menu ONE ON ONE", "menu NORMAL MATCH", "wait 6000")
    $until = (Get-Date).AddSeconds(180)
    for ($k = 1; (Get-Date) -lt $until -and (& $lines "\] match: rule").Count -le $had; $k++) {
        if ($procs[$side].HasExited) { throw "$side exited on its way to the offline match" }
        # ("The changes you've made will be lost": NO is its default - LEFT and A)
        In $side @($(if ($k % 6) { "press A 200" } else { "press LEFT 200"; "wait 500"; "press A 200" }), "wait 2500"); Start-Sleep 4
    }
    In $side @("shot offline_match")
    if ((& $lines "\] match: rule").Count -le $had) { throw "no offline match started ($side)" }
    $timings["offline_match_$(if ($side -ne "host") { "${side}_" })s"] = Since
    $until = (Get-Date).AddSeconds((Seconds $o.play))
    while ((Get-Date) -lt $until) {
        if ($procs[$side].HasExited) { throw "$side exited in the offline match" }
        In $side @("press LEFT 500", "press X 150"); Start-Sleep 3
    }
}
function Compare-Dumps([string]$prefix) {  # the lockstep check: the same match clock, the same state
    $checks = @()
    foreach ($n in ($o.clock -split ',' | Where-Object { $_ })) {
        $name = "{0}state_clock_{1:D6}.json" -f $prefix, [int]$n
        $h = Join-Path $out "host\$name"
        foreach ($jside in $joiners) {
        if ($drop -and $drop.done -and $jside -eq $drop.side -and [int]$n -gt $drop.clock) { continue }
        $j = Join-Path $out "$jside\$name"
        if (-not (Test-Path $h) -or -not (Test-Path $j)) { $checks += [ordered]@{ clock = [int]$n; side = $jside; same = $null; note = "a dump is missing (host $(Test-Path $h), $jside $(Test-Path $j))" }; continue }
        $a = Get-Content $h -Raw | ConvertFrom-Json; $b = Get-Content $j -Raw | ConvertFrom-Json
        $diff = @()
        if ($a.match_clock -ne $b.match_clock) { $diff += "match clock $($a.match_clock) / $($b.match_clock)" }
        foreach ($pa in $a.people) {
            $pb = $b.people | Where-Object { $_.index -eq $pa.index }
            if (-not $pb) { $diff += "person $($pa.index) only on the host"; continue }
            # (who by name, its "(id N)" left out: with --join-env SVR2011_TEST_SLOT_SWAP the two games number a mod differently)
            $na = [string]$pa.name -replace ' \(id \d+\)', ''; $nb = [string]$pb.name -replace ' \(id \d+\)', ''
            if ($na -ne $nb) { $diff += "person $($pa.index) name $($pa.name) / $($pb.name)" }
            # (last_move left out: it is the newest move-table lookup, and the match thread looks slots up many times a
            # frame while the dump is written from the frame thread - the 13 Nov 2026 LAN round caught one side mid-scan
            # (slot 8 vs slot 180) at clock 1800 and matched again at 3600; the motion field is the move being played)
            foreach ($f in "position_bits", "motion", "root_bits") { if ([string]$pa.$f -ne [string]$pb.$f) { $diff += "person $($pa.index) $f $($pa.$f) / $($pb.$f)" } }
        }
        $checks += [ordered]@{ clock = [int]$n; side = $jside; same = ($diff.Count -eq 0); differences = $diff }
        }
    }
    return $checks
}
try {
    for ($k = 0; $k -lt 40 -and -not (Get-NetTCPConnection -LocalPort $sp -State Listen -ErrorAction SilentlyContinue); $k++) { Start-Sleep -Milliseconds 500 }
    if ($o.invite) {  # (only friends can be invited: the host's test account adds the joiner's, on this run's own server)
        $of = { param($side, $key) [regex]::Match((Get-Content (Join-Path $kit "lan_$side.toml") -Raw), "(?m)^$key = `"(.*)`"").Groups[1].Value }
        $null = Invoke-RestMethod "http://127.0.0.1:$sp/api/friends" -Method Post -ContentType "application/json" -Headers @{ Authorization = "Bearer $(& $of 'host' 'online_token')" } -Body (@{ add = (& $of 'join' 'online_name') } | ConvertTo-Json)
    }
    # (the fixture's fresh save shows first-start screens after the Start Screen, which the dbg boot's START alone
    # never gets past - no main menu, no ONLINE page: the script's title step first, START / LEFT / A in turn)
    $first = @(if ($o.fixture) { "title" })
    # host: ONLINE (dbg_boot) -> MATCH (it loads slowly) -> PLAYER MATCH -> CREATE SESSION, entrances off, CONTINUE
    Start-Side "host" @("--p2p_port=$hp")
    $toOnline = @($first) + @("until $online")
    if ($o.offlinefirst) {
        In "host" ($toOnline + @("wait 8000"))
        if (-not (Wait-Log "host" ([regex]::Escape($online)) ([Math]::Max(300, $o.wait)))) { throw "the host never got to the menus" }
        Start-Sleep 14
        Play-Offline
        if (-not (Wait-Log "host" "match types: test - person \d+ loses" 240)) { throw "the offline match didn't end (SVR2011_TEST_LOSE)" }
        Start-Sleep 30
        To-MainMenu "after" 28
        $toOnline = @("menu ONLINE")
    }
    In "host" ($toOnline + @("wait $($o.onlinewait)") + @(if ($o.rumble) { "press DOWN 200"; "wait 1500" }) + @("press A 200", "wait 55000", "press DOWN 200", "wait 1500", "press A 200", "wait 12000",
                "press DOWN 200", "wait 1200", "press DOWN 200", "wait 1200", "press A 200", "wait 12000"))
    # (CREATE SESSION's settings: --session <step file> instead, e.g. another match type)
    Make-Session 1 $o.rules
    if (-not (Wait-Log "host" "session .* hosted \(flags 42F" ([Math]::Max(300, $o.wait)))) { throw "the host made no session" }  # (--wait: a slow start too)
    $timings.hosted_s = Since
    if ($o.offlinefirst) { Start-Sleep 15; In "host" @("shot lobby_after_offline"); Start-Sleep 6 } else {
    # joiner: ONLINE -> MATCH -> PLAYER MATCH -> QUICK MATCH -> YES (it finds the host through p2p_peers)
    $joinSteps = @($first) + @("until $online") + @(if ($o.joinonline) { Get-Content $o.joinonline }) + @("wait $($o.onlinewait)") + @(if ($o.rumble) { "press DOWN 200"; "wait 1500" }) + @("press A 200", "wait 55000", "press DOWN 200", "wait 1500", "press A 200", "wait 12000",
                "press A 200", "wait 15000", "press A 200")
    if ($o.away) { Write-Host "svrtest lan: READY for the other device on port $sp" }
    else { Start-Side "join" @("--p2p_port=$jp", "--p2p_address=127.0.0.2", "--p2p_peers=127.0.0.1:$hp") }
    if ($o.joinrow -and -not $o.away) {
        In "join" (@($first) + @("until $online"))
        Pick-Row "join" $o.joinrow
        $joinSteps = @($joinSteps | Select-Object -Skip ($first.Count + 1))
    }
    In "join" $joinSteps
    if (-not (Wait-Log "host" "join remote" ([Math]::Max(300, $o.wait)))) { throw "the joiner didn't join" }  # (--wait: a slow start too)
    $timings.joined_s = Since
    if ($o.games -ge 3) {
        Start-Side "join2" @("--p2p_port=$j2p", "--p2p_address=127.0.0.3", "--p2p_peers=127.0.0.1:$hp")
        In "join2" $joinSteps
        if (-not (Wait-LogN "host" "join remote" 2 300)) { throw "the second joiner didn't join" }
        $timings.joined2_s = Since
    }
    Start-Sleep 12
    Send-Picks 1
    if ($drop -and $drop.load) {  # (gone in the load: the host notices, after p2p_drop_seconds or once it has loaded, and lands in the menus)
        Start-Sleep 60
        In "host" @("shot after_load_drop", "where")
        Play-Offline
    } else {
    $timings.match_s = Since
    Play-Match
    }
    # (the next matches: the first one ends - the caller's SVR2011_TEST_LOSE - the session is deleted and both games come back to
    # the MATCH menu (cursor on PLAYER MATCH); then the host creates a session again, the joiner quick-matches, both pick and play)
    $next = @(if ($o.again) { "" }) + @($o.then)
    $endWait = if ($o.wait) { $o.wait } else { 240 }
    for ($n = 1; $ok -and $n -le $next.Count; $n++) {
        End-Match $n
        if (-not $ok) { break }
        In "host" @("press A 200", "wait 12000", "press DOWN 200", "wait 1200", "press DOWN 200", "wait 1200", "press A 200", "wait 12000")
        Make-Session ($n + 1) $next[$n - 1]
        if (-not (Wait-LogN "host" "session .* hosted \(flags 42F" ($n + 1) 300)) { throw "the host made no session $($n + 1)" }
        $timings["hosted$($n + 1)_s"] = Since
        if ($o.invite -and $n -eq 1) {
            Start-Sleep 25  # (the lobby up; the overlay asks the server for the friends every 20 s)
            In "host" @("press BACK+RB 300", "wait 4000", "shot invite_host", "wait 500", "press A 200", "wait 3000", "press BACK+RB 300")
            if (-not (Wait-Log "host" "online overlay: invited " 40)) { throw "the host's invite never went" }
            if (-not (Wait-Log "join" "online overlay: invite from " 60)) { throw "the joiner never got the invite" }
            In "join" @("press BACK+RB 300", "wait 4000", "shot invite_join", "wait 500", "press A 200")
        } else {
            In "join" @("press A 200", "wait 12000", "press A 200", "wait 15000", "press A 200", "wait 15000", "press A 200")
        }
        if (-not (Wait-LogN "host" "join remote" ($n + 1) 300)) { throw "the joiner didn't join session $($n + 1)" }
        $timings["joined$($n + 1)_s"] = Since
        Start-Sleep 12
        foreach ($s in $sides) { In $s @("shot lobby_$($n + 1)", "wait 500") }
        Send-Picks ($n + 1)
        $timings["match$($n + 1)_s"] = Since
        Play-Match ($n + 1)
    }
    if ($o.thenoffline -and $ok -and -not ($drop -and $drop.load)) {
        End-Match ($next.Count + 1)
        if ($ok) { Play-Offline }
        if ($ok -and $o.thenofflinejoin) { Play-Offline "join" }
    }
    }
    if ($drop -and $ok -and -not $drop.done) { throw "--drop: $($drop.side) never got to clock $($drop.clock) within --play" }
} catch {
    $ok = $false; $why = $_.Exception.Message
} finally {
    $closed = [ordered]@{}
    if ($o.close) {
        # (--close: each game's window asked to close, as a player's click on it; the game runs its own shutdown)
        $closeAt = Get-Date
        foreach ($side in $sides) { $p = $procs[$side]; if ($p -and -not $p.HasExited) { $n = Close-GameWindows $p.Id; $closed[$side] = if ($n) { "closing" } else { "no window to close" } } elseif ($p) { $closed[$side] = "exited before the close" } }
        foreach ($side in $sides) { $p = $procs[$side]; if ($p -and $closed[$side] -eq "closing") { $closed[$side] = if ($p.WaitForExit(40000)) { "exit code $($p.ExitCode) after $([math]::Round(($p.ExitTime - $closeAt).TotalSeconds, 1)) s" } else { "still running 40 s after the close (killed)" } } }
    }
    foreach ($p in $procs.Values) { if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; [void]$p.WaitForExit(15000) } }
    if (-not $srv.HasExited) { Stop-Process -Id $srv.Id -Force -ErrorAction SilentlyContinue }
}
$crashes = @(foreach ($g in @($game, $joinGame, $join2Game | Select-Object -Unique)) { Get-ChildItem (Join-Path $g "UserData\crashes") -Filter "crash_*.*" -ErrorAction SilentlyContinue | Where-Object { $_.CreationTime -gt $t0 } })
if ($joinGame -ne $game) {
    foreach ($f in $crashes) { if ($f.FullName.StartsWith("$joinGame\")) { Copy-Item -LiteralPath $f.FullName (Join-Path $out "join") } }  # (its folder goes)
    try { Remove-SvrJoinFolder $joinGame } catch { Write-Host "svrtest lan: the joiner's folder stays: $($_.Exception.Message)" }
}
if ($join2Game -ne $game) {
    foreach ($f in $crashes) { if ($f.FullName.StartsWith("$join2Game\")) { Copy-Item -LiteralPath $f.FullName (Join-Path $out "join2") } }
    try { Remove-SvrJoinFolder $join2Game } catch { Write-Host "svrtest lan: the second joiner's folder stays: $($_.Exception.Message)" }
}
$crashes = @($crashes | ForEach-Object { $_.Name })

# ---- the lockstep check: the same match clock, the same state
$checks = @(Compare-Dumps "")
if ($matches_done.Count -and -not @($checks | Where-Object { $_.same -ne $null }).Count) { $checks = @($matches_done[-1].lockstep) }  # (nothing online after the last match kept)
if ($ok -and @($checks | Where-Object { $_.same -eq $false }).Count) { $ok = $false; $why = "the games' states differ (lockstep broken?)" }
# (--drop of a joiner with three games: the two left must have a dump both, past the drop)
if ($ok -and $drop -and $drop.side -ne "host" -and $o.games -ge 3 -and -not @($checks | Where-Object { $_.same -and $_.clock -gt $drop.clock }).Count) { $ok = $false; $why = "no dump of both games left after the drop at $($drop.clock) (--clock, --play)" }
# (quit: menu presses that went astray leave three games in step - a pass that shows nothing)
if ($ok -and $drop -and $drop.how -eq "quit" -and $drop.side -ne "host" -and -not (LogHas "host" "drop: the CPU takes over")) { $ok = $false; $why = "the host's log has no takeover: $($drop.side) never quit, or SVR2011_TEST_DROP_LOG=1 isn't set" }
if ($ok -and -not $o.away -and -not ($drop -and $drop.load) -and @($checks | Where-Object { $_.same -eq $null }).Count -eq $checks.Count) { $ok = $false; $why = "no state dumps to compare" }
function Lines([string]$side, [string]$pattern) {
    if (-not (Test-Path (Join-Path $out "$side.log"))) { return @() }
    @(Select-String -Path (Join-Path $out "$side.log") -Pattern $pattern -ErrorAction SilentlyContinue | Select-Object -Last 2 | ForEach-Object { $_.Line.Substring([Math]::Min(40, $_.Line.Length)) })
}
$matchLines = [ordered]@{}; $errs = [ordered]@{}
foreach ($side in $sides) {
    $matchLines[$side] = (Lines $side "\] match: rule")
    $errs[$side] = @(if (Test-Path (Join-Path $out "$side.log")) { Select-String -Path (Join-Path $out "$side.log") -Pattern "\[(error|critical)\]" | Where-Object { $_.Line -notmatch 'BaseHeap|PhysicalHeap|ResolvePath' } }).Count
}
$ports = [ordered]@{ server = $sp; host = $hp; join = $jp }
if ($o.games -ge 3) { $ports.join2 = $j2p }
$result = [ordered]@{
    ok = $ok; why = $why; warning = $warning; command = "lan $($Rest -join ' ')"; ports = $ports; wait_s = $(if ($o.wait) { $o.wait } else { "default (180 / 240)" })
    timings = $timings; lockstep = $checks; matches = $matches_done; chain = $chain
    match = $matchLines
    errors = $errs
    dropped = $(if ($drop) { [ordered]@{ side = $drop.side; clock = $(if ($drop.load) { "load" } else { $drop.clock }); how = $drop.how; ended_at = $drop.done; gone_at = $drop.gone; exit_code = $drop.exit } })
    closed = $closed; crashes = $crashes
    folder = $out; games_left = @($procs.Values | Where-Object { $_ -and -not $_.HasExited }).Count; server_left = -not $srv.HasExited
}
$json = $result | ConvertTo-Json -Depth 5
Set-Content (Join-Path $out "result.json") $json -Encoding UTF8
$json
