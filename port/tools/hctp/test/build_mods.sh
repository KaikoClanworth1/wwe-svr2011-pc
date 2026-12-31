#!/bin/sh
# Builds the HCTP rooms 30-36 and the worlds from the player's disc into E:/SvR2011 Work/hctp/mods/<item>
# (one log each: <item>.log). Usage: sh build_mods.sh [item ...]   (default: all nine)
# Env: HCTP_ISO, PAC11 (the 2011 game folder), HCTP_MODS (out folder).
HERE=$(cd "$(dirname "$0")" && pwd -W)
PORT="$HERE/../../.."
ISO=${HCTP_ISO:-"D:/Roms/Playstation 2/WWE Games/WWE SmackDown! Here Comes the Pain.iso"}
PAC11=${PAC11:-"D:/Xbox Games Ports/WWE Smackdown Vs Raw 2011/Game Files"}
OUT=${HCTP_MODS:-"E:/SvR2011 Work/hctp/mods"}
export TMP="E:/SvR2011 Work/hctp/tmp" TEMP="E:/SvR2011 Work/hctp/tmp"
mkdir -p "$OUT" "$TMP"
ITEMS=${*:-"hctp30 hctp31 hctp32 hctp33 hctp34 hctp35 hctp36 hctpworld hctpfountain"}
for it in $ITEMS; do
  rm -rf "$OUT/$it"
  t0=$(date +%s)
  py "$PORT/tools/backstage_port.py" convert --game hctp --src "$ISO" --item "$it" --out "$OUT/$it" --pac11 "$PAC11" \
     > "$OUT/$it.json" 2> "$OUT/$it.log"
  echo "$it exit $? $(( $(date +%s) - t0 )) s"
done
