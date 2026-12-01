#!/usr/bin/env python3
# limiter_live.py PID apply|revert|status
# FUN_00477850 (frame limiter): while the background loader runs ([0xE55A60] != 0) the frame-rate target becomes 60
# (or 30, [0xF457D4] < 6) fps, eased in with factor 0.15: above 60 fps every area preload is a visible slowdown
# (120 -> ~80 fps). Patch: 0x477904 je -> jmp, the loader no longer changes the target.
import sys, os, signal
pid = int(sys.argv[1]); cmd = sys.argv[2]; A = 0x477904
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
def rd(): m.seek(A); return m.read(2)
if rd() not in (b'\x74\x31', b'\xeb\x31'): sys.exit('unexpected ' + rd().hex())
if cmd in ('apply', 'revert'):
    os.kill(pid, signal.SIGSTOP)
    try: m.seek(A); m.write(b'\xeb' if cmd == 'apply' else b'\x74')
    finally: os.kill(pid, signal.SIGCONT)
print('site', rd().hex(), 'patched' if rd()[0] == 0xeb else 'original', 'loader busy', open(f'/proc/{pid}/mem', 'rb').read(0) or '')
