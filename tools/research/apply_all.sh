#!/bin/sh
# apply_all.sh [PROMPT_KX PROMPT_KY]   Re-apply every live HUD/stud patch at the current resolution (LEGO Pirates).
P=$(ps -eo pid=,comm= | awk 'tolower($0) ~ /legopirates/{print $1; exit}')
[ -n "$P" ] || { echo "game not running"; exit 1; }
cd "$(dirname "$0")"
R=$(python3 -c "import struct;f=open('/proc/$P/mem','rb');f.seek(0xF46540);print(struct.unpack('<f',f.read(4))[0])")
# shift = 0.85 * Ky * 0.775 (3D, camera units), text shift tuned at 32:9 (scaled with the same 0.85)
OUT=$(python3 hud_live.py $P 1 0 ${1:-1} ${2:-1} | head -1); KY=$(echo "$OUT" | awk '{print $NF}')
SH=$(python3 -c "r=$R;ky=$KY;print(0.85*ky*0.775 if r>16/9+0.01 else 0)")
python3 hud_live.py $P $KY $SH ${1:-1} ${2:-1} | head -1
TX=$(python3 -c "r=$R;print(min(1.0,(16/9)/r))")
TS=$(python3 -c "r=$R;print(0 if r<=16/9+0.01 else 1)")
python3 hud_hearts_live.py $P apply >/dev/null
python3 hud_text_live.py $P apply $TX 1 >/dev/null
python3 hud_text_live.py $P shift $(python3 -c "print(0.3315*$TS, 0.324*$TS)") >/dev/null
python3 hud_text_live.py $P y 1
