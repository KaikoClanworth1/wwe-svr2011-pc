# end_run.ps1 - ends one of OUR OWN runs before its time, so that nothing of it stays behind (m2_tour2, 25 Dec: the scripts were stopped with the game,
# and the kit's GAME.lock stayed for an hour and a half). Never stop the scripts by hand: this.
#   end_run.ps1 -Name <run name>
# It ends the list (s9.sh looks for the flag), then only the run's game, by PID; room.ps1 sees that, clears its lock and moves the run's files. If no script of
# the run is left to do that, the lock goes here - only the very one this run made (Clear-OwnLock).
# Dot-sourced (walk.ps1) it only gives the two functions. Exit: 0 all gone, 1 something is left (it says what).
param([string]$Name = '', [string]$Lock = 'E:\SvR2011 Work\hctp\GAME.lock', [string]$Note = 'E:\SvR2011 Work\sym\out\own_lock.txt')

# (the kits' one lock, HCTP's game_lock.ps1: a file with token|name|PID|start|time; its room.ps1 takes it before game2 is changed)
$script:GameLock = $Lock
. (Join-Path $PSScriptRoot '..\..\hctp\test\game_lock.ps1')
# is it somebody's? (one whose process is gone counts as free: the next start takes it over)
function Test-LockHeld { $o = Read-GameLock; [bool]($o -and -not $o.dead) }

# (as our room.ps1 has made it: the run's name and the lock's token)
function Write-OwnLock([string]$Name, $Process) {
  $o = Read-GameLock
  if (-not $o -or -not $o.token -or $o.pid -ne $Process.Id) { return $false }
  Set-Content -LiteralPath $Note -Value ('{0} {1}' -f $Name, $o.token)
  return $true
}

# takes the lock away only if it is the one noted for this run and its process is gone; -> what it did, in words
function Clear-OwnLock([string]$Name) {
  $o = Read-GameLock
  if (-not $o) { Remove-Item -LiteralPath $Note -ErrorAction SilentlyContinue; return 'lock: none' }
  $w = @((Get-Content -LiteralPath $Note -ErrorAction SilentlyContinue | Select-Object -Last 1) -split ' ')
  if ($w.Count -ne 2 -or $w[0] -ne $Name -or -not $o.token -or $w[1] -ne $o.token) { return 'LOCK LEFT ALONE: it is not the one this run made' }
  if (-not $o.dead) { return 'LOCK LEFT ALONE: its room.ps1 is still at work' }
  if (Get-CimInstance Win32_Process -Filter "Name like 'svr2011%' and not Name like '%Mod Maker%'") { return 'LOCK LEFT ALONE: a game is running' }
  try { Exit-GameLock $o.token } catch { return "LOCK LEFT ALONE: $_" }
  Remove-Item -LiteralPath $Note -ErrorAction SilentlyContinue
  return 'lock: the own one of this run, taken away'
}

if ($MyInvocation.InvocationName -eq '.') { return }
if ($Name -notmatch '^\w{4,}$') { 'end_run.ps1: which run? -Name <run name>'; exit 1 }
Set-Content 'E:\SvR2011 Work\sym\out\END_LIST.flag' $Name
$like = '[\\_ ]' + [regex]::Escape($Name) + '([\\ "]|$)'
$frozen = @(Get-Content 'G:\My Programs\Port Control\frozen.txt' -ErrorAction SilentlyContinue | ForEach-Object { ($_ -split '\|')[0] })
foreach ($g in @(Get-CimInstance Win32_Process -Filter "Name like 'svr2011%'" | Where-Object { $_.CommandLine -match $like })) {
  if ($frozen -contains [string]$g.ProcessId) { "game $($g.ProcessId) is held by Port Control: left alone, nothing ended"; exit 1 }
  Stop-Process -Id $g.ProcessId -Force -Confirm:$false; "game $($g.ProcessId) ended"
}
for ($i = 0; $i -lt 40; $i++) {   # (room.ps1 looks every 5 s, then moves the files)
  $left = @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.ProcessId -ne $PID -and $_.CommandLine -match '(room|walk)\.ps1' -and $_.CommandLine -match $like })
  if (-not $left.Count) { break }
  Start-Sleep 3
}
if ($left.Count) { "STILL AT WORK: $(@($left | ForEach-Object { $_.ProcessId }) -join ', ')"; exit 1 }
$t = Clear-OwnLock $Name; $t
if ($t -like 'LOCK*') { exit 1 }
exit 0
