#!/usr/bin/env python3
# find_proj.py PID OUT.json: find perspective-projection-like 4x4 float matrices in the game's writable memory.
# Shape (D3D, row-major): [sx 0 0 0 | 0 sy 0 0 | a b q +-1 | 0 0 r 0]  (a, b small: off-centre allowed).
import sys, struct, json
import numpy as np
pid, out = int(sys.argv[1]), sys.argv[2]
f = open(f'/proc/{pid}/mem', 'rb'); found = []
for l in open(f'/proc/{pid}/maps'):
    p = l.split()
    if not p[1].startswith('rw'): continue
    lo, hi = (int(x, 16) for x in p[0].split('-'))
    if hi > 0x80000000 or hi - lo > 0x20000000: continue
    try: f.seek(lo); b = f.read(hi - lo)
    except OSError: continue
    a = np.frombuffer(b[: len(b) // 4 * 4], dtype='<f4')
    if a.size < 16: continue
    with np.errstate(all='ignore'):
        m11 = np.abs(a[11:]); cand = np.nonzero((np.abs(m11 - 1) < 1e-4))[0]
    for i in cand:
        if i + 16 > a.size: continue
        m = a[i:i + 16]
        if not np.all(np.isfinite(m)): continue
        if any(abs(m[k]) > 1e-5 for k in (1, 2, 3, 4, 6, 7, 12, 13, 15)): continue
        if not (0.05 < abs(m[0]) < 20 and 0.05 < abs(m[5]) < 20): continue
        found.append({'addr': int(lo + i * 4), 'sx': float(m[0]), 'sy': float(m[5]), 'q': float(m[10]), 'r': float(m[14]), 'm11': float(m[11])})
json.dump(found, open(out, 'w'))
print(len(found))
for c in found[:40]: print(hex(c['addr']), {k: round(v, 4) for k, v in c.items() if k != 'addr'})
