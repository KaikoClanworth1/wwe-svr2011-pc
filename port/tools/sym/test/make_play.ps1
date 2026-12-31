# make_play.ps1 - a game folder of its own to play the SYM rooms by hand: the SYM test exe, the sets, the game's data. Starts nothing.
#
#   make_play.ps1 [-Dest <new folder>] [-Rows symworld,symcity,symwinter,sym138] [-GameFiles <installed game>] [-Exe <folder>] [-Mods <sets>] [-PacFrom <older play folder>]
#
# As the test kit's folder (svrtest.ps1): pac\ and pac\menu\ are copies, because the game patches files in them; the big folders it only
# reads (sound, movies, native_shaders, pad_icons, pac's sub-folders) are junctions to the installed game, which is not changed.
# Saves, settings and mods are the new folder's own. Remove it with -Remove: links first, then the folder (never delete it by hand
# with a tool that follows links).
param([string]$Dest = 'E:\SvR2011 Work\sym\play', [string]$Rows = 'symworld,symcity,symwinter,sym138',
      [string]$GameFiles = 'D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\Game Files',
      [string]$Exe = 'E:\SvR2011 Work\sym\exe_s3', [string]$Mods = 'E:\SvR2011 Work\sym\mods_2', [string]$PacFrom = '', [switch]$Remove)
$ErrorActionPreference = 'Stop'
$mark = Join-Path $Dest 'sym_play.txt'
if ($Remove) {
    if (-not (Test-Path -LiteralPath $mark)) { throw "$Dest was not made by make_play.ps1" }
    foreach ($at in $Dest, (Join-Path $Dest 'pac')) {
        Get-ChildItem -LiteralPath $at -Directory -Force | Where-Object { $_.LinkType } | ForEach-Object { [IO.Directory]::Delete($_.FullName) }   # (the link only)
    }
    Remove-Item -LiteralPath $Dest -Recurse -Force; "removed $Dest"; return
}
if (Test-Path -LiteralPath $Dest) { throw "$Dest is there already: -Remove first" }
$rowList = @($Rows -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
if ($rowList.Count -gt 8) { throw 'the game shows at most 8 backstage rows' }
foreach ($p in @("$GameFiles\default.xex", "$GameFiles\pac", "$Exe\svr2011_dbg.exe", "$Mods\_hctp_weapons", "$Mods\_sym_music") + @($rowList | ForEach-Object { "$Mods\$_\manifest.txt" })) {
    if (-not (Test-Path -LiteralPath $p)) { throw "missing: $p" }
}
# (-PacFrom <older play folder on the same drive>: pac files still the installed game's - size and date - become hard links to its. Never the
# two the game patches, string.pac and menu.pac)
function Copy-Pac([string]$from, [string]$to, [string]$old) {
    New-Item -ItemType Directory -Force $to | Out-Null
    foreach ($f in Get-ChildItem -LiteralPath $from -File) {
        $o = if ($old) { Get-Item -LiteralPath (Join-Path $old $f.Name) -ErrorAction SilentlyContinue }
        if ($o -and $f.Name -notin 'string.pac', 'menu.pac' -and $o.Length -eq $f.Length -and $o.LastWriteTimeUtc -eq $f.LastWriteTimeUtc) {
            New-Item -ItemType HardLink -Path (Join-Path $to $f.Name) -Target $o.FullName | Out-Null
        } else { Copy-Item -LiteralPath $f.FullName $to; "  copied $($f.Name), $([math]::Round($f.Length / 1MB)) MB" }
    }
}
function Copy-Files([string]$from, [string]$to) {
    New-Item -ItemType Directory -Force $to | Out-Null
    Get-ChildItem -LiteralPath $from -File | ForEach-Object { Copy-Item -LiteralPath $_.FullName $to }
}
function Add-Link([string]$at, [string]$to) { New-Item -ItemType Junction -Path $at -Target $to | Out-Null }

New-Item -ItemType Directory $Dest | Out-Null
Set-Content $mark "made by make_play.ps1; links into $GameFiles - remove with make_play.ps1 -Remove"
$oldPac = if ($PacFrom) { Join-Path $PacFrom 'pac' } else { '' }
Copy-Pac "$GameFiles\pac" "$Dest\pac" $oldPac
foreach ($d in Get-ChildItem -LiteralPath "$GameFiles\pac" -Directory) {
    if ($d.Name -eq 'menu') { Copy-Pac $d.FullName "$Dest\pac\menu" $(if ($oldPac) { "$oldPac\menu" }) } else { Add-Link "$Dest\pac\$($d.Name)" $d.FullName }
}
foreach ($d in 'sound', 'movies', 'native_shaders', 'pad_icons') { if (Test-Path -LiteralPath "$GameFiles\$d") { Add-Link "$Dest\$d" "$GameFiles\$d" } }
foreach ($f in 'default.xex', 'plist360.arc', 'plist360_4x3.arc', 'nxeart') { if (Test-Path -LiteralPath "$GameFiles\$f") { Copy-Item -LiteralPath "$GameFiles\$f" $Dest } }
Copy-Files $Exe $Dest
New-Item -ItemType Directory "$Dest\Mods\Backstage" | Out-Null
foreach ($m in @('_hctp_weapons', '_sym_music') + $rowList) { Copy-Item -LiteralPath "$Mods\$m" "$Dest\Mods\Backstage\$m" -Recurse }
# (the test folder's settings, with sound and the keyboard as a pad; never the live server)
Set-Content "$Dest\svr2011.toml" -Encoding ascii @'
online_server = "http://127.0.0.1:9"
online_enabled = false
gpu_plugin = "xenos"
native_renderer = "main"
input_backend = "xinput"
resolution = "720p"
resolution_scale = 2
fullscreen = false
vsync = true
window_width = 1600
window_height = 900
audio_mute = false
mnk_mode = true
'@
# (backstage mods are off in every normal start: no_mods.h)
Set-Content "$Dest\Play SYM.cmd" -Encoding ascii "@echo off`r`ncd /d `"%~dp0`"`r`nset SVR2011_TEST_BACKSTAGE_MODS=1`r`nstart `"`" svr2011_dbg.exe"
"made $Dest with $($rowList -join ', ') - start it with 'Play SYM.cmd'"
