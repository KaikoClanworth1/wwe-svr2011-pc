# baseline.ps1 - the baseline runs of every HCTP room and world (room.ps1), then watch.py and sheet.py on each.
#   baseline.ps1 [-Items hctp30,hctp31,...] [-Kinds walk,ai,door] [-Prefix r2_] [-Suffix 2] [-ModsDir <mods folder>]
# walk: 160 s scripted walk, person 2 pinned (-Park auto), a state every 60 frames (the per-update log has the rest), a shot every 10 s;
# ai: a 3 minute CPU-vs-CPU match, a state every 60 frames (fps stays near true), a shot every 15 s;
# door (worlds): CPU-vs-CPU with SVR2011_TEST_HCTP_ROOF=tour (a door every 6 s), 150 s, a shot every 3 s.
# Runs land in E:\SvR2011 Work\hctp\runs\<prefix><item>_<kind><suffix> (prefix b_ = the baseline; an older one of that
# name is replaced - give a later build its own prefix).
param([string]$Items = "hctp30,hctp31,hctp32,hctp33,hctp34,hctp35,hctp36,hctpworld,hctpfountain",
      [string]$Kinds = "", [string]$Prefix = "b_", [string]$Suffix = "", [string]$ModsDir = "",
      [string]$Exe = $(throw "name the build: -Exe <folder>\svr2011_dbg.exe"))
$room = Join-Path $PSScriptRoot "room.ps1"
$runs = "E:\SvR2011 Work\hctp\runs"
foreach ($it in $Items -split ',') {
    $world = $it -in "hctpworld", "hctpfountain"
    $roomArg = if ($ModsDir) { Join-Path $ModsDir $it } else { $it }   # (-ModsDir: e.g. E:\SvR2011 Work\hctp\mods_next)
    $todo = if ($Kinds) { $Kinds -split ',' } elseif ($world) { @("door") } else { @("walk", "ai") }
    foreach ($k in @($todo)) {
        $name = "$Prefix$($it)_$k$Suffix"
        if (Test-Path (Join-Path $runs $name)) { Remove-Item -Recurse -Force (Join-Path $runs $name) }
        Write-Host "==== $name $(Get-Date -Format HH:mm:ss)"
        switch ($k) {
            "walk" { & $room -Room $roomArg -Mode walk -Secs 160 -ShotEvery 10 -StateEvery 60 -Env "SVR2011_TEST_HCTP_IDLE1=1" -Name $name -Exe $Exe }   # (IDLE1, not the park aid: PARK1 dragged him through walls, e13_hctp32_walk u 18-30)
            "ai" { & $room -Room $roomArg -Mode ai -Secs 180 -ShotEvery 15 -StateEvery 60 -Name $name -Exe $Exe }
            "door" { & $room -Room $roomArg -Mode ai -Secs 150 -ShotEvery 3 -StateEvery 30 -Env "SVR2011_TEST_HCTP_ROOF=tour" -Name $name -Exe $Exe }
        }
        $dir = Join-Path $runs $name
        if (Test-Path $dir) {
            $env:HCTP_MODS = $(if ($ModsDir) { $ModsDir } else { "E:\SvR2011 Work\hctp\mods_b53" })
            & py (Join-Path $PSScriptRoot "watch.py") $dir --mod $it | Select-Object -First 40
            & py (Join-Path $PSScriptRoot "sheet.py") $dir --cols 4 --width 400 | Out-Null
        }
    }
}
