# gdb -p PID -batch -x callers_gdb.py  (env FUNCS="0x7c4350,0x6ce180,...", OUT, SECS, MAXHITS)
# Hardware breakpoints (no code is written) on up to 4 draw functions; for every hit, the return address and the first
# stack arguments. At the end, one line per (function, caller) with its hit count and the first arguments seen, so two
# runs (an element on screen / not on screen) can be compared to find who draws it. STACK=1 adds the code addresses
# found on the stack at the first hit of each pair. Then detach.
import gdb, struct, time, os
inf = gdb.selected_inferior()
def rd(a, n): return bytes(inf.read_memory(a, n))
for sig in ('SIGUSR1','SIGUSR2','SIGSEGV','SIGILL','SIGBUS','SIGFPE','SIGALRM','SIGIO','SIGPIPE','SIGCHLD','SIGQUIT','SIGPWR','SIGXCPU','SIGWINCH'):
    gdb.execute(f'handle {sig} nostop noprint pass', to_string=True)
funcs = [int(x, 16) for x in os.environ['FUNCS'].split(',')][:4]
for f in funcs: gdb.execute(f'hbreak *{f:#x}', to_string=True)
deadline = time.monotonic() + float(os.environ.get('SECS', '5')); maxh = int(os.environ.get('MAXHITS', '20000'))
seen, hits = {}, 0
while time.monotonic() < deadline and hits < maxh:
    try: gdb.execute('continue', to_string=True)
    except gdb.error: break
    eip = int(gdb.parse_and_eval('$eip')) & 0xffffffff; esp = int(gdb.parse_and_eval('$esp')) & 0xffffffff
    w = struct.unpack('<9I', rd(esp, 36)); ret = w[0]
    key = (eip, ret)
    if key not in seen:
        args = [struct.unpack('<f', struct.pack('<I', v))[0] for v in w[1:9]]
        stk = ''
        if os.environ.get('STACK'):
            stk = ' stack ' + ' '.join(hex(v) for (v,) in struct.iter_unpack('<I', rd(esp, 0x180)) if 0x401000 <= v < 0xa32000)
        seen[key] = [0, stk + ' args ' + ' '.join(f'{a:.3f}' if abs(a) < 1e5 and (a == 0 or abs(a) > 1e-4) else f'#{v:x}' for a, v in zip(args, w[1:9]))]
    seen[key][0] += 1; hits += 1
gdb.execute('delete', to_string=True); gdb.execute('detach')
with open(os.environ.get('OUT', 'callers.log'), 'w') as out:
    out.write(f'hits {hits}\n')
    for (f, r), (n, a) in sorted(seen.items()):
        out.write(f'func {f:#x} ret {r:#x} x{n}{a}\n')
