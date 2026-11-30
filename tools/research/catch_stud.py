# gdb -p PID -batch -x catch_stud.py : breakpoint at FUN_00729810 (stud award); log the stud object pointer
# (param_1 = [esp+4]), its first 0x140 bytes as floats/ints, and the callers; detach after MAXHITS or SECS.
import gdb, struct, time, os
inf = gdb.selected_inferior()
def rd(a, n): return bytes(inf.read_memory(a, n))
for sig in ('SIGUSR1','SIGUSR2','SIGSEGV','SIGILL','SIGBUS','SIGFPE','SIGALRM','SIGIO','SIGPIPE','SIGCHLD','SIGQUIT','SIGPWR','SIGXCPU','SIGWINCH'):
    gdb.execute(f'handle {sig} nostop noprint pass', to_string=True)
out = open(os.environ.get('OUT', 'catch_stud.log'), 'w', buffering=1)
gdb.execute('break *0x729810', to_string=True)
deadline = time.monotonic() + float(os.environ.get('SECS', '60')); hits = 0; maxh = int(os.environ.get('MAXHITS', '3'))
while time.monotonic() < deadline and hits < maxh:
    try: gdb.execute('continue', to_string=True)
    except gdb.error: break
    esp = int(gdb.parse_and_eval('$esp')) & 0xffffffff
    obj = struct.unpack('<I', rd(esp + 4, 4))[0]
    stk = [hex(w) for (w,) in struct.iter_unpack('<I', rd(esp, 0x200)) if 0x401000 <= w < 0xa32000][:16]
    raw = rd(obj, 0x140)
    fl = struct.unpack('<80f', raw); it = struct.unpack('<80I', raw)
    out.write(f'HIT obj={obj:#x} stack={stk}\n')
    for i in range(0, 80, 4):
        out.write(f'  +{i*4:03x}: ' + '  '.join(f'{fl[i+j]:11.4g}/{it[i+j]:08x}' for j in range(4)) + '\n')
    hits += 1
gdb.execute('delete', to_string=True); gdb.execute('detach')
