# game_lock.ps1 - one test game at a time in port\runs\svrtest\game2 (HCTP's and SYM's kits; 25 Dec 2026: two starts in the same second mixed two builds).
# Dot-source it, then:
#   $token = Enter-GameLock <name>        BEFORE anything in game2 is changed. One step (CreateNew): throws when somebody has it.
#   Set-GameLockPid $token <game's PID>   once the game runs: the lock is the game's from then on
#   Watch-GameLock $token <game's PID>    a hidden helper takes the lock away when that game has ended (for a script that ends before its game)
#   Exit-GameLock $token                  takes it away, only if it is this start's own
# The file holds: token|name|PID|that process's start as file time|when. A lock whose process is gone is taken over, with a line that says so.
# An old lock (a folder, from the kits before 25 Dec) counts as taken and is never touched. -Watch / -Token: the helper's own call.
param([int]$Watch = 0, [string]$Token = "", [string]$Path = "")
if ($Path) { $script:GameLock = $Path } elseif (-not $script:GameLock) { $script:GameLock = "E:\SvR2011 Work\hctp\GAME.lock" }
$script:GameLockFile = $PSCommandPath

function Get-LockStart([int]$id) { try { (Get-Process -Id $id -ErrorAction Stop).StartTime.ToFileTimeUtc() } catch { 0 } }
function Read-GameLock {   # -> $null: nobody; else @{ token; name; pid; start; when; dead }
    if (Test-Path -LiteralPath $script:GameLock -PathType Container) { return @{ token = ""; name = "a lock of the old kind (a folder)"; pid = 0; start = 0; when = ""; dead = $false } }
    for ($k = 0; $k -lt 20; $k++) {   # (just being written: look again)
        if (-not (Test-Path -LiteralPath $script:GameLock)) { return $null }
        $w = @()
        try { $w = @(([IO.File]::ReadAllText($script:GameLock)).Trim() -split '\|') } catch { }
        if ($w.Count -ge 5) {
            $now = Get-LockStart ([int]$w[2])
            return @{ token = $w[0]; name = $w[1]; pid = [int]$w[2]; start = [long]$w[3]; when = $w[4]; dead = ($now -eq 0 -or [Math]::Abs($now - [long]$w[3]) -gt 20000000) }
        }
        Start-Sleep -Milliseconds 100
    }
    @{ token = ""; name = "a lock that can't be read"; pid = 0; start = 0; when = ""; dead = $false }
}
function Use-LockGate([scriptblock]$do) {   # one at a time looks at, takes or changes the lock (a file held open; it goes with its process)
    $g = $null; $until = (Get-Date).AddSeconds(20)
    while (-not $g) {
        try { $g = [IO.File]::Open("$($script:GameLock).gate", 'OpenOrCreate', 'ReadWrite', 'None') } catch { if ((Get-Date) -gt $until) { throw "game lock: its gate stays held" }; Start-Sleep -Milliseconds 50 }
    }
    try { & $do } finally { $g.Close() }
}
function Write-LockText([string]$mode, [string]$text) {
    $b = [Text.Encoding]::ASCII.GetBytes($text); $f = [IO.File]::Open($script:GameLock, $mode, 'Write', 'None')
    try { $f.Write($b, 0, $b.Length) } finally { $f.Close() }
}
function Enter-GameLock([string]$name) {
    $token = [guid]::NewGuid().ToString("N"); $name = $name -replace '[|\r\n]', '_'
    Use-LockGate {
        $o = Read-GameLock
        $dir = "D:\Xbox Games Ports\WWE Smackdown Vs Raw 2011\port\runs\svrtest\game2\"
        $g = @(Get-CimInstance Win32_Process -Filter "Name like 'svr2011%'" | Where-Object { ([string]$_.ExecutablePath).StartsWith($dir, [StringComparison]::OrdinalIgnoreCase) })
        if ($g) { throw "game lock: a game still runs in game2 (PID $($g[0].ProcessId)) - not started" }   # (also when its lock is gone)
        if ($o -and $o.dead) {
            Write-Host "game lock: taken over from $($o.name) (PID $($o.pid) is gone, lock from $($o.when))"
            Remove-Item -LiteralPath $script:GameLock -Force
        } elseif ($o) { throw "game lock: taken by $($o.name), PID $($o.pid), since $($o.when) - not started" }
        try { Write-LockText 'CreateNew' "$token|$name|$PID|$(Get-LockStart $PID)|$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')" } catch { throw "game lock: taken in the same moment - not started ($($_.Exception.Message))" }
    }
    Write-Host "game lock: taken for $name"
    $token
}
function Set-GameLockPid([string]$token, [int]$id) {
    Use-LockGate {
        $o = Read-GameLock
        if (-not $o -or $o.token -ne $token) { throw "game lock: it isn't this start's any more" }
        Write-LockText 'Create' "$token|$($o.name)|$id|$(Get-LockStart $id)|$($o.when)"
    }
}
function Exit-GameLock([string]$token) {
    if (-not $token) { return }
    Use-LockGate { $o = Read-GameLock; if ($o -and $o.token -eq $token) { Remove-Item -LiteralPath $script:GameLock -Force } }
}
function Watch-GameLock([string]$token, [int]$id) {
    Start-Process powershell -WindowStyle Hidden -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$($script:GameLockFile)`" -Watch $id -Token $token -Path `"$($script:GameLock)`"" | Out-Null
}
if ($Watch) {
    try { Wait-Process -Id $Watch -ErrorAction Stop } catch { }
    Start-Sleep -Milliseconds 500
    Exit-GameLock $Token
}
