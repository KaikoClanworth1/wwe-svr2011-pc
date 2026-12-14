# LOOK D step 0b (game2, hidden, muted, scripted): the game's own brand change in MY WWE - which bytes it writes and
# what happens to a tag team. The months-in save's copy; SVR2011_TEST_BRAND_WATCH logs the brand bytes and teams.
param([string]$Name = "explore", [string[]]$Steps = @(), [string]$Goto = "")
$kit = if ($env:SVR2011_UNIVERSE_KIT) { $env:SVR2011_UNIVERSE_KIT } else { throw "set SVR2011_UNIVERSE_KIT to the kit folder - README.md" }
$dbg = "$PSScriptRoot\..\..\out\build\DebugSuiteUni\svr2011_dbg.exe"
$svr = if ($env:SVR2011_SVRTEST) { $env:SVR2011_SVRTEST } else { "$PSScriptRoot\..\dev\svrtest.ps1" }  # (from a worktree: the main checkout's svrtest and its shared game folders - README)
$ud = "$kit\ud"
$out = "$kit\proof\forms\$Name"
Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$out\shots" | Out-Null
robocopy "$kit\saves_months" "$ud\Saves" /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
$route = @("title", "menu UNIVERSE", "until universe edit: the button bar's set found", "wait 8000", "where") + $(if ($Goto) { @("pressuntil DOWN universe edit: test - gone to", "wait 3000") } else { @() }) + $Steps + @("wait 3000", "where")
$file = "$kit\fm_route.txt"; Set-Content $file -Value $route -Encoding ascii
$env:SVR2011_TEST_UNIVERSE_LOG = "1"; $env:SVR2011_AFFINITY = "FF00"; $env:SVR2011_TEST_BRAND_WATCH = $null; $env:SVR2011_TEST_EXTRA_LAYOUT_DUMP = $null; $env:SVR2011_TEST_EDIT_GOTO = $(if ($Goto) { $Goto } else { $null })
$a = @("script", $file, "--exe", $dbg, "--userdata", $ud, "--name", "fm$Name", "--wait", "300", "--quit", "6s", "--slot", "2", "--arg", "--extra_universe=true", "--arg", "--dbg_from=start", "--arg", "--dbg_shot=every:3:60")
& $svr @a *> "$out\run.txt"
$m = Select-String -Path "$out\run.txt" -Pattern '"folder":\s+"(.+)"'
$d = if ($m) { $m.Matches[0].Groups[1].Value -replace '\\\\', '\' } else { "" }
if ($d -and (Test-Path "$d\game.log")) {
    Copy-Item "$d\game.log" "$out\game.log"
    Copy-Item "$d\shot_*.png" "$out\shots\" -ErrorAction SilentlyContinue
    Remove-Item $d -Recurse -Force
    Select-String -Path "$out\game.log" -Pattern "universe edit: (forms|test - gone)|script input: (where:|all steps)|script input: (where:|all steps)" | ForEach-Object { $_.Line -replace '^.*\] \[t\d+\] ', '' }
} else { "NO RUN FOLDER" }
Remove-Item $file -Force -ErrorAction SilentlyContinue


