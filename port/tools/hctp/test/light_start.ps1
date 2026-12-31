# light_start.ps1 - dot-sourced by room.ps1 and played_start.ps1: easy on drive D: (22 Dec, the coordinator's terms).
# Wait-DiskCalm: returns once no linker runs and D: was calm (< 0.08 s an access) three checks in a row; throws after
#   more than 2 minutes slow (> 0.25 s) in one go - then stop the queue and tell the coordinator.
# Get-LightSvrtest: branch main's svrtest.ps1 as committed (only its tools path set), written to E:.
# Test-SameMods: true when game2 already holds these mods and this exe - then the start passes --keep-mods (nothing copied);
#   after it the run must show the asked room ("a match loads", the row chosen), else do a normal start.
# Port Control (the user's app) freezes builds and test games; frozen.txt: "pid|start as file time|name" a line.
# A frozen game on that list is waited for, however long, never stopped or resumed (Main, 22 Dec).
$script:PortControlList = "G:\My Programs\Port Control\frozen.txt"
function Test-Listed([int]$id) {
    $p = Get-Process -Id $id -ErrorAction SilentlyContinue
    if (-not $p -or -not (Test-Path $PortControlList)) { return $false }
    $t = 0; try { $t = $p.StartTime.ToFileTimeUtc() } catch { }
    foreach ($l in @(Get-Content $PortControlList -ErrorAction SilentlyContinue)) {
        $w = $l -split '\|'
        if ($w.Count -ge 2 -and $w[0] -eq "$id" -and (-not $t -or [Math]::Abs([long]$w[1] - $t) -lt 20000000)) { return $true }
    }
    $false
}
function Test-Suspended([int]$id) {
    $p = Get-Process -Id $id -ErrorAction SilentlyContinue
    if (-not $p) { return $false }
    $th = @($p.Threads); $th.Count -gt 0 -and @($th | Where-Object { $_.ThreadState -eq 'Wait' -and $_.WaitReason -eq 'Suspended' }).Count -ge $th.Count
}
function Wait-DiskCalm {
    $calm = 0; $slowSince = $null; $said = ""
    while ($calm -lt 3) {
        $b = @(Get-Process -Name link, lld-link -ErrorAction SilentlyContinue | Where-Object { -not (Test-Listed $_.Id) })   # (a build Port Control holds frozen is no load)
        if ($b) { $calm = 0; $slowSince = $null; if ($said -ne "build") { Write-Host "gate: a linker runs ($($b[0].ProcessName)) $(Get-Date -f HH:mm:ss) - waiting"; $said = "build" }; Start-Sleep 15; continue }
        $v = ((Get-Counter '\PhysicalDisk(1 d:)\Avg. Disk sec/Transfer' -SampleInterval 4 -MaxSamples 2).CounterSamples | Measure-Object CookedValue -Average).Average
        if ($v -lt 0.08) { $calm++; $slowSince = $null; continue }
        $calm = 0
        if ($v -gt 0.25) {
            if (-not $slowSince) { $slowSince = Get-Date }
            if (((Get-Date) - $slowSince).TotalSeconds -gt 120) { throw "gate: D: SLOW for over 2 minutes ($([math]::Round($v,2)) s) - stop and tell the coordinator" }
        } else { $slowSince = $null }
        if ($said -ne "slow") { Write-Host "gate: D: at $([math]::Round($v,2)) s $(Get-Date -f HH:mm:ss) - waiting"; $said = "slow" }
    }
    Write-Host "gate: D: calm $(Get-Date -f HH:mm:ss)"
    Show-Build "at the start"
}
# (a compile beside the run: its frame rates and timings are not judged)
function Show-Build([string]$when) {
    $c = @(Get-Process -Name clang, clang-cl, clang++, cl, lld-link, link -ErrorAction SilentlyContinue | Where-Object { -not (Test-Listed $_.Id) })
    Write-Host $(if ($c) { "build beside $when ($($c.Count) x $($c[0].ProcessName)): frame rates and timings NOT judged" } else { "no build $when" })
}
function Sync-Mod([string]$src, [string]$dst) {  # (robocopy: only files whose size or time differ)
    robocopy $src $dst /MIR /R:3 /W:1 /NP /NDL /NJH /NJS /NFL | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy $src -> $dst : $LASTEXITCODE" }
}
# (the rooms' shared folders, _hctp_music and _hctp_weapons: no manifest, so svrtest doesn't copy them)
function Sync-Shared([string]$mods, [string]$game2, [string[]]$skip = @()) {
    foreach ($d in @(Get-ChildItem $mods -Directory -Filter "_hctp_*" | Where-Object { $_.Name -notin $skip })) {
        Sync-Mod $d.FullName (Join-Path $game2 "Mods\Backstage\$($d.Name)")
        Write-Host "shared: $($d.Name)"
    }
}
function Get-LightSvrtest([string]$main, [string]$work) {  # (branch main's svrtest.ps1: the checkout's own may lack --keep-mods)
    $to = Join-Path $work "tmp\svrtest_main.ps1"
    $s = (& git -C $main show "main:port/tools/dev/svrtest.ps1") -join "`r`n"
    $r = '$tools = Split-Path $PSScriptRoot -Parent'
    if ($LASTEXITCODE -or $s.IndexOf($r) -lt 0 -or $s.IndexOf("--keep-mods") -lt 0) { throw "light_start: main's svrtest.ps1 not usable" }
    # (the game reads _hctp_weapons at start-up: the shared folders beside the --mods rooms go in before it starts)
    $at = "# --slots <file>:"
    if ($s.IndexOf($at) -lt 0) { throw "light_start: no place for the shared folders in main's svrtest.ps1" }
    $add = 'if ($o.mods -and $o.mods -ne "none" -and -not $o.keepmods) { foreach ($sd in @($(if ($env:HCTP_KIT_SHARED) { $env:HCTP_KIT_SHARED } else { ($o.mods -split ",") | ForEach-Object { Split-Path $_ } }) | Select-Object -Unique | Where-Object { $_ } | ForEach-Object { Get-ChildItem $_ -Directory -Filter "_hctp_*" } | Where-Object { $_.Name -ne $env:HCTP_KIT_SKIP })) { New-Item -ItemType Directory -Force (Join-Path $game "Mods\Backstage") | Out-Null; Copy-Item -Recurse $sd.FullName (Join-Path $game "Mods\Backstage\$($sd.Name)") } }'
    $s = $s.Insert($s.IndexOf($at), "$add`r`n")
    # (HCTP_PEOPLE="EDGE,KANE": the wrestlers of this match; svrtest itself clears SVR2011_TEST_MATCH)
    if ($env:HCTP_PEOPLE) {
        $c = 'foreach ($v in "SVR2011_TEST_MATCH", "SVR2011_TEST_RULE", "SVR2011_NATIVE_SHADERS") { [Environment]::SetEnvironmentVariable($v, $null, "Process") }'
        if ($s.IndexOf($c) -lt 0) { throw "light_start: no place for HCTP_PEOPLE in main's svrtest.ps1" }
        $s = $s.Replace($c, "$c`r`n`$env:SVR2011_TEST_MATCH = 'people=$($env:HCTP_PEOPLE)'")
    }
    [IO.File]::WriteAllText($to, $s.Replace($r, "`$tools = '" + (Join-Path $main "tools") + "'"), (New-Object Text.UTF8Encoding $true))
    $to
}
# Test-SameMods: game2's Mods\Backstage holds exactly these mods (each file's size + time) and the last start used this exe.
function Test-SameMods([string]$game2, [string[]]$mods, [string]$exe, [string]$work) {
    $bs = Join-Path $game2 "Mods\Backstage"; $names = @($mods | ForEach-Object { Split-Path $_ -Leaf })
    $e = Get-Item $exe; $stamp = "$($e.FullName)|$($e.Length)|$($e.LastWriteTimeUtc.Ticks)"
    $f = Join-Path $work "tmp\game2_exe.txt"
    $old = if (Test-Path $f) { (Get-Content $f -Raw).Trim() } else { "" }
    [IO.File]::WriteAllText($f, $stamp)
    if ($old -ne $stamp -or -not (Test-Path $bs)) { return $false }
    $have = @(Get-ChildItem $bs -Directory | Where-Object { $_.Name -notlike "_hctp_*" } | ForEach-Object { $_.Name })
    if (Compare-Object $have $names) { return $false }
    if (Get-ChildItem (Join-Path $game2 "Mods") -Directory | Where-Object { $_.Name -notin "Backstage", ".convert", "ArenaOverlay", "PacOverlay" }) { return $false }
    $mods = @($mods) + @(Get-ChildItem $(if ($env:HCTP_KIT_SHARED) { $env:HCTP_KIT_SHARED } else { Split-Path $mods[0] }) -Directory -Filter "_hctp_*" | ForEach-Object { $_.FullName })   # (the shared folders too)
    foreach ($m in $mods) {
        $d = @(robocopy $m (Join-Path $bs (Split-Path $m -Leaf)) /MIR /L /NJH /NJS /NP /NDL | Where-Object { $_.Trim() })
        if ($LASTEXITCODE -ne 0 -or $d) { return $false }
    }
    $true
}
