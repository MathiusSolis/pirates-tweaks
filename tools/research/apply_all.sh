#!/bin/sh
# apply_all.sh [PROMPT_KX PROMPT_KY]   Re-apply every live HUD/stud patch at the current resolution (LEGO Pirates).
# Spread: the corner groups move outward by Sndc = 0.748 * (1 - (16/9)/ratio) in screen units (0.374 at 32:9, 0 at
# 16:9), converted to camera units for the 3D elements (x / sx_world * 1.455) and to text units (0.886 / 0.866 for the
# player 2 / player 1 side, tuned by eye at 32:9).
P=$(ps -eo pid=,comm= | awk 'tolower($0) ~ /legopirates/{print $1; exit}')
[ -n "$P" ] || { echo "game not running"; exit 1; }
cd "$(dirname "$0")"
# FOV=<multiplier> (env): camera field of view multiplier (1 = original), applied first so every factor follows it
python3 fovmul_live.py $P ${FOV:-1} >/dev/null
# wait until the camera uses the new value (expected (1/ratio + 0.75) * 0.5 * FOV; up to 10 s, slower in background)
python3 -c "
import struct, time
f = open('/proc/$P/mem', 'rb')
def rd(a): f.seek(a); return struct.unpack('<f', f.read(4))[0]
want = (rd(0xE06F28) + 0.75) * 0.5 * ${FOV:-1}
for _ in range(100):
    if abs(rd(0xE06F20) - want) < 1e-3: break
    time.sleep(0.1)
"
OUT=$(python3 hud_live.py $P 1 0 ${1:-1} ${2:-1} | head -1)
set -- $OUT ${1:-1} ${2:-1}
R=$2; FOV=$4; KY=$8; PKX=${9:-1}; PKY=${10:-1}
eval $(python3 -c "
import math
r, fov = $R, $FOV
s = max(0.0, 0.748 * (1 - (16 / 9) / r))
sx = 1 / (math.tan(fov / 2) * r)
print('SH=%f TP=%f TN=%f TX=%f KX=%f PY=%f PDX=%f' % (s * 1.455 / sx, s * 0.886, s * 0.866, min(1.0, (16 / 9) / r),
      $KY * r / (16 / 9), $KY * (0.949 if r > 16 / 9 + 0.01 else 1), -0.02 * max(0.0, 1 - (16 / 9) / r)))")
python3 hud_live.py $P $KY $SH $PKX $PKY | head -1
python3 hud_hearts_live.py $P apply >/dev/null
python3 limiter_live.py $P apply >/dev/null   # stutter fix
python3 hud_text_live.py $P apply $TX 1 >/dev/null
python3 hud_text_live.py $P shift $TP $TN >/dev/null
python3 hud_text_live.py $P y 1
# chapter panel icons (bottle, compass): x * Kx, size * Ky, y * Ky*0.949, compass -0.01 at 32:9 (tuned by eye)
DXP=$PDX python3 panel_live.py $P $KX $KY $PY >/dev/null
# key "(K)" under a character to buy: drawn from the (corrected) portrait record -> undo the portrait correction
python3 prompt_text_live.py $P $(python3 -c "import math; r, fov = $R, $FOV; print(1 / $KX, 1 / $KY)") >/dev/null
echo "shift 3D $SH, text $TP / $TN"
