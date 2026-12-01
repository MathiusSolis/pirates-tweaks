#!/usr/bin/env python3
# hud_hearts_live.py PID apply|revert   FUN_007cd020 (hearts; thiscall: ecx, char, x, y, spacing 0.195, scale 1.0, ...)
# when called from the HUD function (ret 0x9467C0..0x949000): x, y *= KP (0xA319F4); spacing *= KH (scale untouched) (0xA319F0).
import sys, os, signal, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from lpcommon import xs_esp
pid = int(sys.argv[1]); cmd = sys.argv[2]
SITE, CAVE, KH, KP = 0x7CD020, 0xA31B00, 0xA319F0, 0xA319F4
PRO = bytes.fromhex('558bec83e4f0')
u32 = lambda v: struct.pack('<I', v)
def fm(off, k): return bytes([0xd9, 0x44, 0x24, off, 0xd8, 0x0d]) + u32(k) + bytes([0xd9, 0x5c, 0x24, off])
body = xs_esp(8, KP, 0xA319EC) + fm(0xc, KP) + fm(0x10, KH)
code = bytes.fromhex('813c24') + u32(0x9467C0) + b'\x72' + bytes([9 + len(body)]) \
     + bytes.fromhex('813c24') + u32(0x949000) + b'\x73' + bytes([len(body)]) + body + PRO
code += b'\xe9' + struct.pack('<i', (SITE + 6) - (CAVE + len(code) + 5))
hook = b'\xe9' + struct.pack('<i', CAVE - (SITE + 5)) + b'\x90'
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
def rd(a, n): m.seek(a); return m.read(n)
os.kill(pid, signal.SIGSTOP)
try:
    if cmd == 'apply':
        if rd(SITE, 6) not in (PRO, hook): sys.exit('unexpected')
        m.seek(CAVE); m.write(code); m.seek(SITE); m.write(hook)
    elif cmd == 'revert': m.seek(SITE); m.write(PRO)
finally: os.kill(pid, signal.SIGCONT)
print('site', rd(SITE, 6).hex())
