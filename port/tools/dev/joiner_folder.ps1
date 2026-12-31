# svrtest lan --join-mods: the joiner's own game folder, beside the host's (runs\svrtest\game<slot>_join), so that its
# Mods can differ from the host's. The game data is links: pac\'s files are hard links to the host's test folder's
# private copies (never to Game Files; the game patches one by renaming a new file over it, which only undoes that
# link), the rest is junctions as svrtest.ps1 prepare makes them. Only the exe, its DLLs, a few small files and the
# joiner's mods are copies. Removed after the run.

$SvrJoinMark = ".svrtest_join"  # (only a folder with this file in it is ever removed)

function Get-SvrLinks([string]$dir) {  # (the junctions below it; never walks into one)
    foreach ($d in Get-ChildItem -LiteralPath $dir -Directory -Force) {
        if ($d.Attributes -band [IO.FileAttributes]::ReparsePoint) { $d.FullName } else { Get-SvrLinks $d.FullName }
    }
}

function Remove-SvrJoinFolder([string]$dir) {
    if (-not (Test-Path -LiteralPath $dir)) { return }
    if ($dir -notmatch '\\runs\\svrtest\\game[^\\]*_join$' -or -not (Test-Path -LiteralPath (Join-Path $dir $SvrJoinMark))) { throw "svrtest lan: $dir isn't a joiner's folder of svrtest lan - left alone" }
    # (the junctions first, each by itself: Remove-Item -Recurse can empty what a junction points at)
    foreach ($l in @(Get-SvrLinks $dir)) { [IO.Directory]::Delete($l, $false) }
    if (@(Get-SvrLinks $dir).Count) { throw "svrtest lan: $dir still has junctions - not removed" }
    Remove-Item -LiteralPath $dir -Recurse -Force
}

function New-SvrJoinFolder([string]$game, [string]$dir = "${game}_join") {  # (before svrtest.ps1 prepare --slot <slot>_join, which fills in the rest)
    Remove-SvrJoinFolder $dir
    New-Item -ItemType Directory -Force (Join-Path $dir "pac\menu") | Out-Null
    Set-Content -LiteralPath (Join-Path $dir $SvrJoinMark) "svrtest lan --join-mods: removed after the run"
    foreach ($sub in "pac", "pac\menu") {
        foreach ($f in Get-ChildItem -LiteralPath (Join-Path $game $sub) -File) {
            New-Item -ItemType HardLink -Path (Join-Path $dir "$sub\$($f.Name)") -Target $f.FullName | Out-Null
        }
    }
    $dir
}

function Edit-SvrJoinFile([string]$dir, [string]$file) {  # (--join-change: one byte more at the end of the joiner's own copy)
    $path = [IO.Path]::GetFullPath((Join-Path $dir "Mods\$file"))
    if (-not $path.StartsWith((Join-Path $dir "Mods") + "\", [StringComparison]::OrdinalIgnoreCase)) { throw "svrtest lan: --join-change $file is outside the joiner's Mods" }
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "svrtest lan: --join-change: the joiner has no Mods\$file" }
    $s = [IO.File]::Open($path, [IO.FileMode]::Append)
    try { $s.WriteByte(10) } finally { $s.Close() }
}
