#!/usr/bin/env python3
# prompt_text_live.py PID KX KY   FUN_005a8510 (text: str, x, y, ...) called from the floating portrait routine
# (ret 0x41B146: the key "(K)" under a character to buy; its record is corrected for the portrait, the text must not
# be: KX = KF/Kx, KY = KF/Ky): x *= KX, y *= KY. Cave 0xA31F00, factors 0xA31FF0/0xA31FF4.
import sys, os, signal, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from lpcommon import fm_esp, u32
pid = int(sys.argv[1]); SITE, CAVE, K = 0x5A8510, 0xA31F00, 0xA31FF0
ORIG = bytes.fromhex('8b442430d944241c')
body = fm_esp(8, K) + fm_esp(0xc, K + 4)
code = bytes.fromhex('813c24') + u32(0x41B146) + b'\x75' + bytes([len(body)]) + body + ORIG
code += b'\xe9' + struct.pack('<i', (SITE + 8) - (CAVE + len(code) + 5))
hook = b'\xe9' + struct.pack('<i', CAVE - (SITE + 5)) + b'\x90\x90\x90'
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
m.seek(SITE); cur = m.read(8)
os.kill(pid, signal.SIGSTOP)
try:
    m.seek(K); m.write(struct.pack('<2f', float(sys.argv[2]), float(sys.argv[3])))
    if cur in (ORIG, hook):
        m.seek(CAVE); m.write(code); m.seek(SITE); m.write(hook)
    else: print('unexpected', cur.hex())
finally: os.kill(pid, signal.SIGCONT)
m.seek(SITE); print('site', m.read(8).hex())
