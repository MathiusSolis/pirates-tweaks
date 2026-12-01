#!/usr/bin/env python3
# fovmul_live.py PID MUL   Gameplay camera field of view = (1/ratio + 0.75) * 0.5 (FUN at 0x7F8D80 and 0x7F9EA0, the
# "* 0.5" at 0x7F8D9B / 0x7F9EB5); point both multiplications to our double 0.5*MUL at 0xA317D0. MUL 1 = original.
import sys, os, signal, struct
pid, mul = int(sys.argv[1]), float(sys.argv[2])
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
os.kill(pid, signal.SIGSTOP)
try:
    m.seek(0xA317D0); m.write(struct.pack('<d', 0.5 * mul))
    for s in (0x7F8D9B, 0x7F9EB5):
        m.seek(s); assert m.read(2) == b'\xdc\x0d'
        m.seek(s + 2); m.write(struct.pack('<I', 0xA317D0 if mul != 1 else 0xA727B0))
finally:
    os.kill(pid, signal.SIGCONT)
print('fov multiplier', mul)
