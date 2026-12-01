#!/usr/bin/env python3
# hyst_live.py PID apply [FACTOR] | factor F | revert | status
# Preload ping-pong fix (same as StutterFix for The Complete Saga). FUN_00732620 builds the list of level exits with
# their distance (entry +4) and exit index (+0x14, stored at 0x7328AB); FUN_007cadd0 preloads the nearest exit's area
# and drops the preload when the nearest exit changes ([0xF76548] = exit being / already preloaded). Where two exits
# are almost equidistant (dock beach) it reloads every 1-2 s. Hook: distance of the already preloaded exit *= FACTOR.
import sys, os, signal, struct
pid = int(sys.argv[1]); cmd = sys.argv[2]
SITE, CAVE, K = 0x7328A4, 0xA31F80, 0xA31FE0
# Hook before the index store; 0x7328AE is a jump target of the loop's skip branches, so it must stay intact.
ORIG = bytes.fromhex('8946f08b442430')        # mov [esi-0x10], eax ; mov eax, [esp+0x30] (exit index)
code = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'asm', 'hyst.bin'), 'rb').read()   # asm/asm_hyst.s
code += b'\xe9' + struct.pack('<i', 0x7328AB - (CAVE + len(code) + 5))
assert CAVE + len(code) <= K
hook = b'\xe9' + struct.pack('<i', CAVE - (SITE + 5)) + b'\x90\x90'
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
def rd(a, n): m.seek(a); return m.read(n)
def stop(f):
    os.kill(pid, signal.SIGSTOP)
    try: f()
    finally: os.kill(pid, signal.SIGCONT)
if cmd == 'apply':
    cur = rd(SITE, 7)
    if cur not in (ORIG, hook): sys.exit('unexpected ' + cur.hex())
    f = float(sys.argv[3]) if len(sys.argv) > 3 else 0.5
    stop(lambda: (m.seek(K), m.write(struct.pack('<f', f)), m.seek(CAVE), m.write(code), m.seek(SITE), m.write(hook)))
elif cmd == 'factor': m.seek(K); m.write(struct.pack('<f', float(sys.argv[3])))
elif cmd == 'revert': stop(lambda: (m.seek(SITE), m.write(ORIG)))
print('site', rd(SITE, 7).hex(), 'factor', struct.unpack('<f', rd(K, 4))[0], 'preloaded exit', struct.unpack('<i', rd(0xF76548, 4))[0])
