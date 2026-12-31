#!/bin/bash
# overlay_set.sh <label> <svr2011_dbg.exe> <mods folder, Windows path> [only]: near top-down shots of the turnable props with their
# collision drawn over them (yellow; the room's other collision grey), to see whether a model sits on its collision and
# which way it faces. One run per prop: runs\ov_<label>_<prop>, sheet: overlay_sheet.py <label>.
# The test camera's lens is 17 degrees, not mirrored (22 Dec: the ladder of room 30 against its collision).
L=$1; X=$2; M=$3; ONLY=$4; R="E:/SvR2011 Work/hctp/runs"; cd "$(dirname "$0")"
#  prop   room  centre x,z  floor y  size x,z
while read -r p r x z y w d; do
  [ -z "$p" ] && continue; [ -n "$ONLY" ] && [[ ",$ONLY," != *",$p,"* ]] && continue
  [ -e "E:/SvR2011 Work/hctp/tmp/STOP" ] && { echo STOPPED; exit; }
  [ -f "$R/ov_${L}_$p/summary.json" ] && continue
  V=$(py -c "import math;h=max($w/.40,$d/.25)*1.15;print(f'{$x},{$y-h:.1f},{$z+h*.08:.1f},{$x},{$y},{$z}')")
  case $p in   # (views of their own: the window from the front; the cart in its garage, 7th number = build 27's wider lens)
    550) V="186,-14,-420,186,-14,-529";;
    220) V="195,-26,-503,195,-12,-532,100";;
  esac
  EV="SVR2011_TEST_HCTP_IDLE1=1"; S=8; E=3; [ $p = 512 ] && EV="$EV;SVR2011_TEST_HCTP_ROOF=props" S=24 E=1  # (512: the helicopter hovers over the roof edge)
  echo "== $p room $r view $V"
  powershell -NoProfile -ExecutionPolicy Bypass -File room.ps1 -Room "$M\\hctp$r" -Exe "$X" -Mode idle -Secs $S -ShotEvery $E -StateEvery 600 -Env "$EV" -View "$V" -Name "ov_${L}_$p" 2>&1 </dev/null | grep --line-buffered -a 'gate\|mods:\|build\|NOT RUN\|^room \|rror\|throw' | cut -c1-170
  echo "$r $V" > "$R/ov_${L}_$p/view.txt"
done <<'SET'
202 30 145 -425 0 24 32
207 30 249 -452 0 26 30
220 30 195 -530 0 28 32
310 31 149 -470 0 74 30
318 31 139 -339 0 74 30
320 31 195 -381 0 46 28
430 32 131 -418 0 80 12
435 32 103 -414 0 30 14
550 33 186 -529 -14 38 26
512 33 38.5 -458.6 -61 80 60
700 35 281 -444 0 54 54
705 35 361 -364 0 44 52
700b 36 281 -423 0 54 54
707 36 235 -469 0 76 76
SET
