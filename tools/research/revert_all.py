#!/usr/bin/env python3
# revert_all.py PID   Restore the original bytes at every live hook site (caves stay, unused).
import sys, os, signal
pid = int(sys.argv[1])
SITES = {
    0x7E3698: 'f6869000000002', 0x6CE180: '558bec83e4f0', 0x7C4350: '558bec83e4f0', 0x7CD020: '558bec83e4f0',
    0x5AF6B0: '8b442444d9442430', 0x5A8510: '8b442430d944241c', 0x6EB641: 'd9054076f500', 0x6EB6E3: 'd9054076f500',
    0x6CE3F0: '558bec83e4f0', 0x897050: '8b44240883ec3c', 0x477904: '7431', 0x6EB667: 'd915b0d1f600', 0x6EB70B: 'd915b4d1f600',
}
m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
os.kill(pid, signal.SIGSTOP)
try:
    for a, h in SITES.items():
        o = bytes.fromhex(h); m.seek(a); cur = m.read(len(o))
        if cur != o and cur[:1] in (b'\xe9', b'\xe8', b'\xeb'):
            m.seek(a); m.write(o); print(hex(a), 'restored')
        else:
            print(hex(a), 'original' if cur == o else 'unexpected ' + cur.hex())
finally:
    os.kill(pid, signal.SIGCONT)
