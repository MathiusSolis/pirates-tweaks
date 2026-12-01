#!/usr/bin/env python3
# [DXP=.. DXN=..] panel_live.py PID KX KSIZE [KYPOS]   (DXP/DXN: extra outward shift right/left side)   FUN_006ce3f0 (3D model: x, y, z, sx, sy, sz, ...) when called from FUN_00819970 (chapter
# panel / counters with an icon, ret 0x819970..0x81A600): x *= KX, y and sizes *= KY. Cave 0xA31B60, factors 0xA31BF0.
import sys, os, signal, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from lpcommon import fm_esp, xs2_esp, u32
pid = int(sys.argv[1]); SITE, CAVE, K = 0x6CE3F0, 0xA31B60, 0xA31BF0
PRO = bytes.fromhex('558bec83e4f0')
body = xs2_esp(4, K, 0xA31CE0) + fm_esp(8, K + 8) + fm_esp(0x10, K + 4) + fm_esp(0x14, K + 4) + fm_esp(0x18, K + 4)
# ranges: FUN_00819970 + bottle layers (0x819970..0x81A600) and FUN_0081b120 (pause screen bottle, 0x81B120..0x81B500)
code = bytes.fromhex('813c24') + u32(0x819970) + b'\x72' + bytes([27 + len(body)]) \
     + bytes.fromhex('813c24') + u32(0x81A600) + b'\x72' + bytes([18]) \
     + bytes.fromhex('813c24') + u32(0x81B120) + b'\x72' + bytes([9 + len(body)]) \
     + bytes.fromhex('813c24') + u32(0x81B500) + b'\x73' + bytes([len(body)]) + body + PRO
code += b'\xe9' + struct.pack('<i', (SITE + 6) - (CAVE + len(code) + 5))
assert CAVE + len(code) <= K
hook = b'\xe9' + struct.pack('<i', CAVE - (SITE + 5)) + b'\x90'
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
m.seek(SITE); cur = m.read(6)
os.kill(pid, signal.SIGSTOP)
try:
    m.seek(K); m.write(struct.pack('<3f', float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]) if len(sys.argv) > 4 else float(sys.argv[3])))
    m.seek(0xA31CE0); m.write(struct.pack('<2f', float(os.environ.get('DXP', 0)), -float(os.environ.get('DXN', 0))))
    if cur in (PRO, hook): m.seek(CAVE); m.write(code); m.seek(SITE); m.write(hook)
    else: print('unexpected', cur.hex())
finally: os.kill(pid, signal.SIGCONT)
m.seek(SITE); print('site', m.read(6).hex())
