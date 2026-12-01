#!/usr/bin/env python3
# hud_text_live.py PID apply KPOS KSIZE | set KPOS KSIZE | revert
# FUN_005af6b0 (text draw: text, x, y, 1.0, sx, sy, sz, ...) called from the HUD function FUN_009467c0
# (return address 0x9467C0..0x949000): x, y *= KPOS, sizes *= KSIZE. Cave 0xA31A80, factors 0xA319F8/0xA319FC.
import sys, os, signal, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from lpcommon import xs_esp, xs2_esp
pid = int(sys.argv[1]); cmd = sys.argv[2]
DT = 0xA31A7C   # (old)
DTAB = 0xA31A70  # text outward shift (NDC): +0 for x>=0 (P2 side), +4 for x<0 (P1 side, stored negative)
SITE, CAVE, KT, KS, KTY = 0x5AF6B0, 0xA31A80, 0xA319F8, 0xA319FC, 0xA31A78
ORIG = bytes.fromhex('8b442444d9442430')
u32 = lambda v: struct.pack('<I', v)
def fm(off, k): return bytes([0xd9, 0x44, 0x24, off, 0xd8, 0x0d]) + u32(k) + bytes([0xd9, 0x5c, 0x24, off])
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
def rd(a, n): m.seek(a); return m.read(n)
body = xs2_esp(8, KT, DTAB) + fm(0xc, KTY) + fm(0x14, KS) + fm(0x18, KS) + fm(0x1c, KS)
code = bytes.fromhex('813c24') + u32(0x9467C0) + b'\x72' + bytes([9 + len(body) - len(body)])  # placeholder
code = bytes.fromhex('813c24') + u32(0x942000) + b'\x72' + bytes([7 + 2 + len(body)]) \
     + bytes.fromhex('813c24') + u32(0x949000) + b'\x73' + bytes([len(body)]) + body + ORIG
code += b'\xe9' + struct.pack('<i', (SITE + 8) - (CAVE + len(code) + 5))
hook = b'\xe9' + struct.pack('<i', CAVE - (SITE + 5)) + b'\x90\x90\x90'
def stop(f):
    os.kill(pid, signal.SIGSTOP)
    try: f()
    finally: os.kill(pid, signal.SIGCONT)
def setk(a, b): m.seek(KT); m.write(struct.pack('<2f', a, b))
if cmd == 'apply':
    cur = rd(SITE, 8)
    if cur not in (ORIG, hook): sys.exit('unexpected ' + cur.hex())
    def go():
        setk(float(sys.argv[3]), float(sys.argv[4])); m.seek(CAVE); m.write(code); m.seek(SITE); m.write(hook)
    stop(go)
elif cmd == 'set': setk(float(sys.argv[3]), float(sys.argv[4]))
elif cmd == 'shift': m.seek(DTAB); m.write(struct.pack('<2f', float(sys.argv[3]), -float(sys.argv[4] if len(sys.argv) > 4 else sys.argv[3])))
elif cmd == 'y': m.seek(KTY); m.write(struct.pack('<f', float(sys.argv[3])))
elif cmd == 'revert': stop(lambda: (m.seek(SITE), m.write(ORIG)))
print('site', rd(SITE, 8).hex(), 'Kx', struct.unpack('<f', rd(KT, 4))[0], 'Ky', struct.unpack('<f', rd(KTY, 4))[0], 'Ksize', struct.unpack('<f', rd(KS, 4))[0])
