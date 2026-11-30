# gdb -p PID -batch -x watch_multi.py  (env ADDRS="0x..,0x..", OUT, SECS, MAXHITS): hardware write-watch on up to 4
# dwords; log EIP, which address, new value, instructions before EIP and code addresses on the stack; then detach.
import gdb, struct, time, os
inf = gdb.selected_inferior()
def rd(a, n): return bytes(inf.read_memory(a, n))
for sig in ('SIGUSR1','SIGUSR2','SIGSEGV','SIGILL','SIGBUS','SIGFPE','SIGALRM','SIGIO','SIGPIPE','SIGCHLD','SIGQUIT','SIGPWR','SIGXCPU','SIGWINCH'):
    gdb.execute(f'handle {sig} nostop noprint pass', to_string=True)
addrs = [int(x, 16) for x in os.environ['ADDRS'].split(',')]
out = open(os.environ.get('OUT', 'watch_multi.log'), 'w', buffering=1)
for a in addrs: gdb.execute(f'watch *(int*){a:#x}', to_string=True)
last = {a: struct.unpack('<i', rd(a, 4))[0] for a in addrs}
deadline = time.monotonic() + float(os.environ.get('SECS', '40')); hits = 0; maxh = int(os.environ.get('MAXHITS', '8'))
while time.monotonic() < deadline and hits < maxh:
    try: gdb.execute('continue', to_string=True)
    except gdb.error: break
    eip = int(gdb.parse_and_eval('$eip')) & 0xffffffff; esp = int(gdb.parse_and_eval('$esp')) & 0xffffffff
    now = {a: struct.unpack('<i', rd(a, 4))[0] for a in addrs}
    changed = [f'{a:#x}:{last[a]}->{now[a]}' for a in addrs if now[a] != last[a]]; last = now
    stk = [hex(w) for (w,) in struct.iter_unpack('<I', rd(esp, 0x200)) if 0x401000 <= w < 0xa32000][:14]
    out.write(f'HIT eip={eip:#x} {changed} stack={stk}\n{gdb.execute(f"x/8i {eip - 24:#x}", to_string=True)}\n'); hits += 1
gdb.execute('delete', to_string=True); gdb.execute('detach')
