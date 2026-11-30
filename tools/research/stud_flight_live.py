#!/usr/bin/env python3
# stud_flight_live.py PID apply K [KY] | k K | ky KY | revert | status   (LEGO Pirates of the Caribbean, Steam 1.1.0.0)
# FUN_007e3590 (esi = flying effect record, 0xE0 bytes) projects the stud's world start into camera units
# ([esi+0x58] x) and computes the start size ([esi+0x70]); every path then reaches 0x7E3698
# `test byte [esi+0x90], 2` (7 bytes). Hook there -> cave 0xA31800: x *= K, size *= K, the original test (its flags
# feed the jne at 0x7E369F), push 0x7E369F; ret. K at 0xA318F0 (read only).
import os, signal, struct, sys
SITE, RESUME, CAVE, KA, KYA = 0x7E3698, 0x7E369F, 0xA31800, 0xA318F0, 0xA318F4
ORIG = bytes.fromhex('f6869000000002')
def fmul(off, k=KA): return bytes.fromhex('d946') + bytes([off]) + b'\xd8\x0d' + struct.pack('<I', k) + bytes.fromhex('d95e') + bytes([off])
code = fmul(0x58) + fmul(0x70) + fmul(0x5c, KYA) + ORIG + b'\x68' + struct.pack('<I', RESUME) + b'\xc3'
hook = b'\xe9' + struct.pack('<i', CAVE - (SITE + 5)) + b'\x90\x90'
pid = int(sys.argv[1]); mem = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
def rd(a, n): mem.seek(a); return mem.read(n)
def wr(a, b):
    os.kill(pid, signal.SIGSTOP)
    try: mem.seek(a); mem.write(b)
    finally: os.kill(pid, signal.SIGCONT)
site, cmd = rd(SITE, 7), sys.argv[2]
if cmd == 'status':
    print('site', site.hex(), 'patched' if site == hook else 'original' if site == ORIG else '?', 'K', struct.unpack('<f', rd(KA, 4))[0], 'KY', struct.unpack('<f', rd(KYA, 4))[0])
elif cmd == 'apply':
    if site != ORIG: sys.exit('site not original')
    if rd(CAVE, 0x100) != b'\0' * 0x100: sys.exit('cave not empty')
    ky = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
    wr(KA, struct.pack('<f', float(sys.argv[3]))); wr(KYA, struct.pack('<f', ky)); wr(CAVE, code); wr(SITE, hook); print('applied K', sys.argv[3], 'KY', ky)
elif cmd == 'k':
    wr(KA, struct.pack('<f', float(sys.argv[3]))); print('K', sys.argv[3])
elif cmd == 'ky':
    wr(KYA, struct.pack('<f', float(sys.argv[3]))); print('KY', sys.argv[3])
elif cmd == 'revert':
    wr(SITE, ORIG); print('reverted')
