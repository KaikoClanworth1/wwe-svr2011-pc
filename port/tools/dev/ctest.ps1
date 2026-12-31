# ctest - controlled tests: one line a test, PASS or FAIL (docs/CONTROLLED_TESTS.md; src/debug_suite/ctest.cpp).
# For us only (tools\dev is never packaged). Needs svr2011_dbg.exe (tools\dev\build_dbg.cmd).
#
#   ctest.ps1 <test file | folder | pack name | all> [more ...] [--repeat <n>] [--single] [--slot <n>] [--exe <path>]
#             [--backend d3d12|vulkan|d3d11] [--mods <folder,...>] [--userdata <dir>] [--lines <n>] [--speed <n>]
#
# Tests are tools\dev\ctests\<pack>\<name>.test ("weapons" = that folder; "all" = every pack). Each runs in a hidden,
# muted game booted straight into its match (svrtest match --boot): nobody is a CPU - a person without steps stands.
# Tests with the same match, seed, mods and args lines share one game start, one after the other (the start is
# nearly all of a test's time), with the pause menu's RESTART MATCH between them (ctests\_restart.test; --no-restart:
# without, --between <file>: another helper); --single: every test a start of its own.
# --in-start n: each test n times in ONE start, one after the other (the game resets health and clears the ring
# between them; a test must end with empty hands) - the cheap way to show a test gives the same result each time.
# A start that ends early - a crash, a match that ended under a test - costs only the test it happened in: the
# tests after it run in a new start. --repeat n: each test n times: the same result each
# time is the proof that a test is a controlled one - the runs' traces (every motion and health change with its frame
# and place: <run folder>\<n>_<name>.trace.txt) are compared, and a last line a test says "same" or how they differ.
# --speed n: n world updates a frame (fast-forward); the trace must stay the same as at speed 1.
# A test's own lines for the runner: match, seed, limit, mods <folder,...> (Mods folders to load), args <game options>.
# Output: "PASS <name> (<frames> frames)" / "FAIL <name>: <why>" / "NOTRUN <name>: <why>" (its set-up never came:
# a "need" line, or the people not standing - neither passed nor failed) a test, then on a FAIL its picture's path and the
# log's last lines (--lines, default 6), and a last line "ctest: <n> passed, <m> failed". Exit code: the failures.
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$packs = Join-Path $here "ctests"
$o = @{ repeat = 1; single = $false; pass = @(); lines = 6; inStart = 1; between = ""; noRestart = $false }
$targets = @()
for ($i = 0; $i -lt $Rest.Count; $i++) {
    $a = $Rest[$i]; $v = if ($i + 1 -lt $Rest.Count) { $Rest[$i + 1] } else { "" }
    switch -regex ($a) {
        '^--repeat$' { $o.repeat = [int]$v; $i++; continue }
        '^--lines$' { $o.lines = [int]$v; $i++; continue }
        '^--batch$' { continue }  # (the normal way now)
        '^--single$' { $o.single = $true; continue }
        '^--keep-mods$' { $o.pass += $a; continue }  # (svrtest's: the slot's Mods folder as the last run left it)
        '^--share-weapons$' { continue }  # (the normal way now: the match is restarted between the tests of a start)
        '^--no-restart$' { $o.noRestart = $true; continue }  # (no RESTART MATCH between the tests of a start: only the game's field reset)
        '^--in-start$' { $o.inStart = [int]$v; $i++; continue }
        '^--between$' { $o.between = (Resolve-Path $v).Path; $i++; continue }  # (a helper test file run between the tests of a start: its name starts with "_")
        '^--speed$' { $o.pass += "--fast", $v; $i++; continue }
        '^--(slot|exe|backend|mods|userdata)$' { $o.pass += $a, $v; $i++; continue }
        default { if ($a -like "--*") { throw "ctest: unknown option $a" }; $targets += $a }
    }
}
if (-not $targets) { throw "ctest: <test file | folder | pack name | all> (see the top of tools\dev\ctest.ps1)" }
$files = @()
foreach ($t in $targets) {
    $path = if ($t -eq "all") { $packs } elseif (Test-Path $t) { $t } elseif (Test-Path (Join-Path $packs $t)) { Join-Path $packs $t } `
            elseif (Test-Path (Join-Path $packs "$t.test")) { Join-Path $packs "$t.test" } else { throw "ctest: no test, folder or pack '$t'" }
    if ((Get-Item $path).PSIsContainer) { $files += @(Get-ChildItem $path -Recurse -Filter "*.test" | Where-Object { $_.Name -notlike "_*" } | Sort-Object FullName | ForEach-Object { $_.FullName }) }
    else { $files += (Resolve-Path $path).Path }
}
if (-not $files) { throw "ctest: no .test files in $($targets -join ', ')" }

# a test's own lines for the runner: match (the people and the place), seed, limit
function Read-Test([string]$file) {
    $t = @{ file = $file; match = ""; seed = "1"; limit = 1800; mods = ""; args = ""; weapon = $false }
    foreach ($line in Get-Content $file) {
        $l = ($line -replace '#.*$', '').Trim()
        if ($l -match '^match\s+(.+)$') { $t.match = $Matches[1].Trim() }
        elseif ($l -match '^seed\s+(\S+)') { $t.seed = $Matches[1] }
        elseif ($l -match '^limit\s+(\d+)') { $t.limit = [int]$Matches[1] }
        elseif ($l -match '^mods\s+(.+)$') { $t.mods = $Matches[1].Trim() }
        elseif ($l -match '^args\s+(.+)$') { $t.args = $Matches[1].Trim() }
        elseif ($l -match '^weapon\s') { $t.weapon = $true }
    }
    if ($t.match -notmatch 'people=') { throw "ctest: $file has no 'match people=...' line" }
    $t
}
# one game start: these tests, in order
function Run-Game([object[]]$tests) {
    $m = $tests[0].match
    $get = { param($key) if ($m -match "(^| )$key=(.*?)( \w+=|$)") { $Matches[2].Trim() } else { "" } }
    $people = @((& $get "people") -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
    $argsList = @("match", "--boot", "--exe", "dbg", "--name", "ctest")
    for ($k = 0; $k -lt $people.Count; $k++) { $argsList += "--p$($k + 1)", $people[$k] }
    foreach ($key in "arena", "rule") { if ($x = & $get $key) { $argsList += "--$key", $x } }
    if ($x = & $get "attires") { $argsList += "--attire", $x }
    $pads = & $get "pads"
    # (the game has four pads: persons 5 and 6 are CPUs unless the match line says otherwise)
    if (-not $pads) { $pads = (0..($people.Count - 1) | ForEach-Object { if ($_ -le 3) { $_ } else { -1 } }) -join ',' }
    if ($tests[0].mods -and "--mods" -notin $o.pass) {
        foreach ($f in ($tests[0].mods -split ',')) { if (-not (Test-Path $f.Trim())) { foreach ($t in $tests) { Write-Output "SKIP $([IO.Path]::GetFileNameWithoutExtension($t.file)): its mod folder isn't on this PC ($($f.Trim()))"; $script:skipped++ }; return } }
        $argsList += "--mods", $tests[0].mods
    }
    foreach ($x in ($tests[0].args -split '\s+(?=--)' | Where-Object { $_ })) { $argsList += "--arg", $x }
    # (--between: the helper file after every test but the last; the game's trace files count it too)
    # (the default helper between the tests of a start: ctests\_restart.test, the pause menu's RESTART MATCH - the next
    # test begins in a new match, so nothing a test did is left: proven 23 Dec, three repeats with the same motions,
    # frames and health)
    $between = if ($o.between) { $o.between } elseif (-not $o.noRestart -and $tests.Count -gt 1 -and (Test-Path (Join-Path $packs "_restart.test"))) { Join-Path $packs "_restart.test" } else { "" }
    $step = if ($between) { 2 } else { 1 }
    $list = if ($between) { ($tests | ForEach-Object { $_.file }) -join ";$between;" } else { ($tests | ForEach-Object { $_.file }) -join ';' }
    $argsList += "--pads", $pads, "--arg", "--dbg_test=`"$list`"", "--until", "SVRTEST: DONE"
    $argsList += $o.pass
    $env:SVR2011_TEST_RAND_SEED = $tests[0].seed
    # (how long the tests may take once the match runs: their limits at 60 a second - a slow game gets three times
    # that - and a minute)
    $env:SVRTEST_UNTIL_WAIT = [string][int](60 + 3 * (($tests | ForEach-Object { $_.limit + 1800 } | Measure-Object -Sum).Sum / 60))
    try { $json = & (Join-Path $here "svrtest.ps1") @argsList 2>&1 | Out-String }
    catch { $json = ""; $err = "$_" }
    finally { $env:SVR2011_TEST_RAND_SEED = $null; $env:SVRTEST_UNTIL_WAIT = $null }
    $folder = if ($json -match '"folder":\s*"((?:[^"\\]|\\.)*)"') { $Matches[1] -replace '\\\\', '\' } else { "" }
    $told = if ($folder -and (Test-Path (Join-Path $folder "ctest.txt"))) { @(Get-Content (Join-Path $folder "ctest.txt")) } else { @() }
    # (fewer result lines than tests: the start ended early. With the game's own DONE line - a match that ended under
    # a test - the tests after it are nobody's fault: a new start for them. Without it - a crash, a stuck game - the
    # first test without a line takes the blame and the ones after it get a new start.)
    $got = @($told | Where-Object { $_ -match '^(PASS|FAIL|NOTRUN) ' }).Count
    $again = @()
    if ($got -lt $tests.Count -and $tests.Count -gt 1) {
        $blame = if ($told -match '^DONE ') { 0 } else { 1 }
        if ($got + $blame -lt $tests.Count) { $again = @($tests[($got + $blame)..($tests.Count - 1)]) }
        $tests = @($tests[0..([math]::Min($got + $blame, $tests.Count) - 1)])
    }
    $n = 0
    foreach ($t in $tests) {
        $name = [IO.Path]::GetFileNameWithoutExtension($t.file)
        $line = $told | Where-Object { $_ -match '^(PASS|FAIL|NOTRUN) ' } | Select-Object -Skip $n -First 1
        if (-not $line) {
            # (no line for it: the game never got there - why, as shortly as svrtest says it)
            $why = if ($err) { $err } elseif ($json -match '"why":\s*"((?:[^"\\]|\\.)*)"' -and $Matches[1]) { $Matches[1] } else { "the game ended before this test" }
            # (the game never reached the match in svrtest's time - a stalled disk, a PC out of memory: the test was
            # not run, which is not a failure of what it tests)
            $line = if ($why -match "didn.{1,8}t start|within --wait|no .{0,40} in the log") { "NOTRUN ${name}: the game did not reach the match in time - $why" } else { "FAIL ${name}: no result - $why" }
        }
        $n++
        Write-Output $line
        if ($line -match '\(.*trace ([0-9A-F]{8})\)') {
            if (-not $script:traces[$name]) { $script:traces[$name] = @() }
            $script:traces[$name] += [pscustomobject]@{ hash = $Matches[1]; file = (Join-Path $folder "$(($n - 1) * $step + 1)_$name.trace.txt") }
        }
        if ($line -like "PASS*") { $script:passed++; continue }
        if ($line -like "NOTRUN*") { $script:notrun++ } else { $script:failed++ }
        if ($folder) {
            $shot = Get-ChildItem $folder -Filter "shot_999*.png" -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
            if ($shot) { Write-Output "  picture: $($shot.FullName)" }
            $log = Join-Path $folder "game.log"
            if ((Test-Path $log) -and $o.lines -gt 0 -and $line -notlike "NOTRUN*") {
                Write-Output "  log: $log"
                $tail = @(Get-Content $log -Tail 400 | Where-Object { $_ -notmatch '\] fps: |SVRTEST: (FAIL|DONE|the game ends)' })
                $from = [math]::Max(0, $tail.Count - $o.lines)
                for ($k = $from; $k -lt $tail.Count; $k++) { $s = ($tail[$k] -split '\] ', 2)[-1]; Write-Output ("    " + $s.Substring(0, [math]::Min(170, $s.Length))) }
            }
        }
    }
    if ($again) { Run-Game $again }
}

$script:passed = 0; $script:failed = 0; $script:skipped = 0; $script:notrun = 0; $script:traces = @{}
$all = @($files | ForEach-Object { Read-Test $_ })
if ($o.inStart -gt 1) {
    # (each test n times in a start of its own; the traces are compared as with --repeat)
    foreach ($t in $all) { Run-Game @(1..$o.inStart | ForEach-Object { $t }) }
    $o.repeat = 0
}
for ($r = 0; $r -lt $o.repeat; $r++) {
    # (one start for the tests that can share it: the same match, seed, mods and options; the match is restarted
    # between them. --single: a start a test, whatever it is.)
    if ($o.single) { foreach ($t in $all) { Run-Game @($t) } }
    else {
        foreach ($g in ($all | Group-Object { "$($_.match)|$($_.seed)|$($_.mods)|$($_.args)" })) {
            Run-Game @($g.Group)
        }
    }
}
# (repeats: were a test's runs the same? First what must be equal - each person's motions, their frames, the health
# and the presses - then the places, which may differ a little: the largest difference is told, and more than
# $tol units is "not the same". Not a hash: the numbers.)
$tol = 0.5
function Read-Trace([string]$file) {
    $sig = @(); $pos = @()
    foreach ($l in (Get-Content $file -ErrorAction SilentlyContinue)) {
        if ($l -match '^(\d+) (p\d) motion (\d+) x \d+ health (-?\d+) at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)') {
            $sig += "$($Matches[1]) $($Matches[2]) motion $($Matches[3]) health $($Matches[4])"
            $pos += ,@([double]$Matches[5], [double]$Matches[6], [double]$Matches[7])
        } elseif ($l -match '^(\d+) (p\d) press (\S+)') { $sig += "$($Matches[1]) $($Matches[2]) press $($Matches[3])" }
    }
    @{ sig = ($sig -join "`n"); pos = $pos }
}
if ($o.repeat -gt 1 -or $o.inStart -gt 1) {
    foreach ($name in ($script:traces.Keys | Sort-Object)) {
        $runs = @($script:traces[$name] | ForEach-Object { $t = Read-Trace $_.file; $t.file = $_.file; $t })
        $groups = @($runs | Group-Object { $_.sig } | Sort-Object Count -Descending)
        if ($groups.Count -gt 1) {
            Write-Output "${name}: NOT the same - motions, frames or health differ: $(($groups | ForEach-Object { "$($_.Count) run(s)" }) -join ' / ')"
            Write-Output "  compare: $($groups[0].Group[0].file)"
            Write-Output "      and: $($groups[1].Group[0].file)"
            $script:failed++
            continue
        }
        $max = 0.0
        foreach ($r in $runs) { for ($k = 0; $k -lt $r.pos.Count -and $k -lt $runs[0].pos.Count; $k++) { for ($a = 0; $a -lt 3; $a++) { $d = [math]::Abs($r.pos[$k][$a] - $runs[0].pos[$k][$a]); if ($d -gt $max) { $max = $d } } } }
        if ($max -gt $tol) { Write-Output ("${name}: $($runs.Count) runs, the same motions, frames and health, but places up to {0:0.00} apart (more than $tol): NOT the same" -f $max); $script:failed++ }
        else { Write-Output ("${name}: $($runs.Count) runs, the same motions, frames and health; places within {0:0.00}" -f $max) }
    }
}
Write-Output "ctest: $script:passed passed, $script:failed failed$(if ($script:notrun) { ", $script:notrun not run" })$(if ($script:skipped) { ", $script:skipped skipped" })"
exit $script:failed
