#!/usr/bin/env python3
# hud_live.py PID [KPOS [SHIFT]]   Apply everything live (LEGO Pirates, Steam 1.1.0.0):
#  - stud flight cave 0xA31800 (start x/size *Kx, y *Ky, HUD target +0x40/+0x44 *Khud), factors at 0xA318F0/F4/F8
#  - FUN_007c4350 (character HUD element: ring + head; x=arg3, y=arg4, size=arg6) entry: *Khud   cave 0xA31A00
#  - FUN_006ce180 (HUD icon: x,y,z,sx,sy,sz) entry: *Khud unless called from FUN_007c4350   cave 0xA31900
#  Khud = Ky = tan(fov_world/2)/tan(0.65625/2); all factors at 0xA319F0 (single float).
import sys, os, signal, struct, math, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from lpcommon import xs_esp, xs_esi, fm_esp as _f
pid = int(sys.argv[1]); m = open(f'/proc/{pid}/mem', 'r+b', buffering=0)
def rd(a, n): m.seek(a); return m.read(n)
def fl(a): return struct.unpack('<f', rd(a, 4))[0]
def u32(v): return struct.pack('<I', v)
for _ in range(40):
    r, fov, asp = fl(0xF46540), fl(0xE06F20), fl(0xE06F28)
    if r > 0 and abs(asp * r - 1) < 0.01: break
    time.sleep(0.5)
# FOVMUL (env): camera field of view multiplier (patched in fovmul_live.py); the HUD follows the real fov
fov *= float(os.environ.get('FOVMUL', '1'))
ky = math.tan(fov / 2) / math.tan(0.65625 / 2); kx = ky * r / (16 / 9)
print(f'ratio {r:.4f} fov {fov:.4f} Kx {kx:.4f} Ky {ky:.4f}')
KH = 0xA319F0
KP = 0xA319F4   # position factor (1.0 when the layout table itself is scaled)
KPV = float(sys.argv[2]) if len(sys.argv) > 2 else None
DI = 0xA319EC   # horizontal outward shift of the HUD 3D elements (camera units)
DIV = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0
PRO = bytes.fromhex('558bec83e4f0')
def fm_esi(off, k): return bytes([0xd9, 0x46, off, 0xd8, 0x0d]) + u32(k) + bytes([0xd9, 0x5e, off])
def fm_esp(off, k): return bytes([0xd9, 0x44, 0x24, off, 0xd8, 0x0d]) + u32(k) + bytes([0xd9, 0x5c, 0x24, off])
def jmp(frm, to): return b'\xe9' + struct.pack('<i', to - (frm + 5))
patches = []
# stud
# stud: HUD target x (+0x40) shifted outward like the HUD, unless 0 (set later) or a hub coin target ([0xF6D1B0/B4],
# which the hub counter code below already stores scaled).
_a = fm_esi(0x58, 0xA318F0) + fm_esi(0x70, 0xA318F0) + fm_esi(0x5c, 0xA318F4) + fm_esi(0x44, KH)
_sh = xs_esi(0x40, KP, DI)
_chk = bytes.fromhex('50 8b 46 40 01 c0 74 11 8b 46 40 3b 05') + u32(0xF6D1B0) + bytes.fromhex('74 06 3b 05') + u32(0xF6D1B4)
_chk += b'\x58'      # pop eax (flags kept)
# Which effect records get the world -> HUD correction: everything drawn as an icon. Skip the button prompts: their text
# ("(K)", flags 0x1087, no draw routine at +0xD0: drawn by the text loop FUN_007e4770) and their button glyph (draw
# routine 0x7BF320). Corrected: studs (0x72012D, bit 0x400000, no routine), auto-aim marker (0x5010C7, routine
# 0x431FE0), floating portraits (character to buy 0x401087 / 0x41B740, donkey carrot 0x12011087 / 0x40DE80), ...
_body = _a + _chk + b'\x74' + bytes([len(_sh)]) + _sh
_skip_len = 1
# prompts (skip path): only the camera fov change, x/y * KF = tan(fov/2) / tan(fov_game/2) (1 with FOV 1.0), KF at 0xA317C8
_prompt = fm_esi(0x58, 0xA317C8) + fm_esi(0x5c, 0xA317C8)
# auto-aim marker (flags & 0xFFF == 0x0C7) has its own factors (0xA317C0/C4; with the FOV option they differ from
# the studs'): branch to a block at 0xA31F80 that scales x/y and returns to the common tail.
_AIM = 0xA31F80
_isaim = bytes.fromhex('50 8b 86 90 00 00 00 25 ff 0f 00 00 3d c7 00 00 00 58')
_do = b'\x58' + _isaim + b'\x0f\x84' + b'AIMJ' + _body + b'\xeb' + bytes([_skip_len + len(_prompt)])          # pop eax; body; jmp over the skip pop
_sel = bytes.fromhex('50 8b 86 d0 00 00 00 3d 20 f3 7b 00')       # push eax; mov eax,[esi+0xD0]; cmp eax,0x7BF320
_t2 = bytes.fromhex('85 c0')                                        # test eax,eax
_t3 = bytes.fromhex('f7 86 90 00 00 00 00 00 40 00')                # test dword [esi+0x90], 0x400000
# layout: _sel, je SKIP (near), _t2, jnz DO, _t3, jz SKIP (near), DO..., SKIP: pop eax
n_after_je = len(_t2) + 2 + len(_t3) + 6 + len(_do)
n_after_jnz = len(_t3) + 6
n_after_jz = len(_do)
stud = _sel + b'\x0f\x84' + struct.pack('<i', n_after_je) + _t2 + b'\x75' + bytes([n_after_jnz]) + _t3 \
    + b'\x0f\x84' + struct.pack('<i', n_after_jz) + _do + b'\x58' + _prompt + bytes.fromhex('f6869000000002') + b'\x68' + u32(0x7E369F) + b'\xc3'
_tail = 0xA31800 + stud.index(bytes.fromhex('f6869000000002'))
_j = 0xA31800 + stud.index(b'AIMJ') + 4
stud = stud.replace(b'AIMJ', struct.pack('<i', _AIM - _j))
_aim = fm_esi(0x58, 0xA317C0) + fm_esi(0x5c, 0xA317C4) + jmp(_AIM + 24, _tail)
patches.append((0xA31FF8, b'\x00', _AIM, _aim, b'\x00'))   # cave only (dummy site, unchanged)
assert len(stud) < 0xF0
patches.append((0x7E3698, bytes.fromhex('f6869000000002'), 0xA31800, stud, jmp(0x7E3698, 0xA31800) + b'\x90\x90'))
# 6ce180: skip if called from 7c4350 (handled there); hub counter coins (FUN_006eb4d0) are scaled but not shifted.
c = 0xA31D00
def cmpret(v): return bytes.fromhex('813c24') + u32(v)
def jcc(op, frm, to): return bytes([0x0f, op]) + struct.pack('<i', to - (frm + 6))
full = xs_esp(4, KP, DI) + fm_esp(8, KP) + fm_esp(0x10, KH) + fm_esp(0x14, KH) + fm_esp(0x18, KH)
noshift = fm_esp(4, KP) + fm_esp(8, KP) + fm_esp(0x10, KH) + fm_esp(0x14, KH) + fm_esp(0x18, KH)
sizeonly = fm_esp(0x10, KH) + fm_esp(0x14, KH) + fm_esp(0x18, KH)
asz = fm_esp(0x10, 0xA317B0) + fm_esp(0x14, 0xA317B0) + fm_esp(0x18, 0xA317B0)   # aim marker arrows (ret 0x410904): size * KF^2
cursor = fm_esp(4, 0xA317B8) + fm_esp(8, 0xA317BC)   # aim cursor (ret 0x70E5CF): x * ratio/(16/9) * KF, y * KF
# callers by return address: HUD function -> scale + shift; hub counter, 100% stud bar (FUN_009455c0) -> scale only;
# anything else (7c4350 itself, menus, prompts, reticle) untouched.
RANGES = [(0x9467C0, 0x949000, 'full'), (0x6EB4D0, 0x6EB800, 'ns'), (0x9455C0, 0x945A00, 'ns'), (0x896710, 0x896F00, 'sz'), (0x70E400, 0x70E700, 'cur'), (0x410800, 0x410A00, 'asz')]
hdr_len = len(RANGES) * 26 + 5
L = {'ns': c + hdr_len}
L['sz'] = L['ns'] + len(noshift) + 5
L['cur'] = L['sz'] + len(sizeonly) + 5
L['asz'] = L['cur'] + len(cursor) + 5
L['full'] = L['asz'] + len(asz) + 5
L['skip'] = L['full'] + len(full)
icon = b''
for lo, hi, mode in RANGES:
    p = c + len(icon)
    icon += cmpret(lo) + jcc(0x82, p + 7, p + 26) + cmpret(hi) + jcc(0x82, p + 20, L[mode])
icon += jmp(c + len(icon), L['skip'])
assert len(icon) == hdr_len
icon += noshift + jmp(L['ns'] + len(noshift), L['skip']) + sizeonly + jmp(L['sz'] + len(sizeonly), L['skip']) + cursor + jmp(L['cur'] + len(cursor), L['skip']) + asz + jmp(L['asz'] + len(asz), L['skip']) + full + PRO
icon += jmp(c + len(icon), 0x6CE186)
assert c + len(icon) < 0xA31F00, hex(c + len(icon))   # 0xA31E40.. was the old 7c4350 cave (now 0xA31400)
patches.append((0x6CE180, PRO, c, icon, jmp(0x6CE180, c) + b'\x90'))
# 7c4350
site = 0x7C4350; orig = rd(site, 16)
print('7c4350 prologue', orig.hex())
if orig[:6] == PRO or orig[:1] == b'\xe9':
    c = 0xA31400
    # by return address: HUD portraits (HUD fn, and the same during character select) -> scale + shift;
    # character select grid / cursor / move animation -> x *Kx (layout uses (4/3)/ratio), y, size *Ky;
    # big preview -> scale; button prompt -> FP/FPY (test). Anything else untouched.
    MODES = {
        'full':  xs_esp(0x0c, KP, DI) + fm_esp(0x10, KP) + fm_esp(0x18, KH),
        'grid':  fm_esp(0x0c, 0xA318F0) + fm_esp(0x10, KP) + fm_esp(0x18, KH),
        'scale': fm_esp(0x0c, KP) + fm_esp(0x10, KP) + fm_esp(0x18, KH),
        'prompt': fm_esp(0x0c, 0xA31CF8) + fm_esp(0x10, 0xA31CFC),
        'size': fm_esp(0x18, KH),
        # grid <-> HUD portrait move animation (FUN_00403160, esi = anim: x +0x14->+0x18, y +0x1C->+0x20):
        # map each end (|y| > 0.6 = HUD portrait: full, else grid) and lerp with t from y. asm_anim.s
        'anim': open(os.path.join(HERE, 'asm', 'anim.bin'), 'rb').read(),
        'blend': open(os.path.join(HERE, 'asm', 'blend.bin'), 'rb').read(),   # asm_blend.s (free play lineup -> HUD: Y0 0.3, start x*Kx)
        'blendp': open(os.path.join(HERE, 'asm', 'blend_preview.bin'), 'rb').read(),  # big preview -> HUD (Y0 0.375, start x*Ky)
    }
    CALLERS = [(0x9475CA, 'full'), (0x44FB71, 'full'), (0x9570A3, 'full'), (0x957123, 'full'), (0x923E57, 'full'), (0x923ED3, 'full'), (0x450A0D, 'blend'), (0x7D0EC6, 'grid'), (0x7D11C7, 'grid'), (0x7D123D, 'grid'), (0x403445, 'anim'),
               (0x44FDD9, 'blendp'), (0x7BF4ED, 'prompt'), (0x896CF9, 'size'), (0x896D84, 'size')]
    # header: per caller cmp + je (near) to its block; then jmp to PRO; blocks each end with jmp PRO
    hdr = len(CALLERS) * 13 + 5
    blocks, pos = {}, c + hdr
    for name, code in MODES.items():
        blocks[name] = pos; pos += len(code) + 5
    pro = pos
    ch = b''
    for ret, mode in CALLERS:
        p = c + len(ch)
        ch += cmpret(ret) + bytes([0x0f, 0x84]) + struct.pack('<i', blocks[mode] - (p + 13))
    ch += jmp(c + len(ch), pro)
    for name, code in MODES.items():
        ch += code + jmp(c + len(ch) + len(code), pro)
    ch += PRO
    ch += jmp(c + len(ch), site + 6)
    assert c + len(ch) < 0xA317E0, hex(c + len(ch))
    patches.append((site, PRO, c, ch, jmp(site, c) + b'\x90'))
else: print('7c4350 prologue differs, not hooked')
# story mode character wheel: FUN_00897050 (thiscall; [esp+0xC] centre x, +0x10 centre y, +0x14 radius x (already
# divided by the screen ratio), +0x18 radius y): centre like a HUD portrait (Ky + shift), radius x * Kx, radius y * Ky.
# Cave 0xA31A00 (free since the 7c4350 dispatcher moved to 0xA31400).
_w = xs_esp(0x0c, KP, DI) + fm_esp(0x10, KP) + fm_esp(0x14, 0xA318F0) + fm_esp(0x18, KP) + bytes.fromhex('8b44240883ec3c')
_w += jmp(0xA31A00 + len(_w), 0x897057)
assert 0xA31A00 + len(_w) <= 0xA31A70
patches.append((0x897050, bytes.fromhex('8b44240883ec3c'), 0xA31A00, _w, jmp(0x897050, 0xA31A00) + b'\x90\x90'))
# hub counter coins: text width reads [0xF57640] at 0x6EB641/0x6EB6E3 -> call WSTUB (fld W; fmul FW; ret)
WSTUB, FW = 0xA31C00, 0xA31CF0
FWV = r / (16 / 9)
FPV = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
FPYV = float(sys.argv[5]) if len(sys.argv) > 5 else 1.0
wstub = bytes.fromhex('d9054076f500') + b'\xd8\x0d' + u32(FW) + b'\xc3'
# hub coin target stores (fst [0xF6D1B0]/[0xF6D1B4]) -> call stub: store Ky * value (what is drawn), st0 kept
for a, g, st in ((0x6EB667, 0xF6D1B0, 0xA31C20), (0x6EB70B, 0xF6D1B4, 0xA31C40)):
    stub = b'\xd9\xc0\xd8\x0d' + u32(KP) + b'\xd9\x1d' + u32(g) + b'\xc3'
    patches.append((a, b'\xd9\x15' + u32(g), st, stub, b'\xe8' + struct.pack('<i', st - (a + 5)) + b'\x90'))
for a in (0x6EB641, 0x6EB6E3):
    patches.append((a, bytes.fromhex('d9054076f500'), WSTUB, wstub, b'\xe8' + struct.pack('<i', WSTUB - (a + 5)) + b'\x90'))
os.kill(pid, signal.SIGSTOP)
try:
    m.seek(FW); m.write(struct.pack('<f', FWV))
    m.seek(0xA317F0); m.write(struct.pack('<f', 0.6))
    m.seek(0xA317E0); m.write(struct.pack('<4f', 0.375, 1 / (0.745 - 0.375), 0.3, 1 / (0.745 - 0.3)))
    m.seek(0xA31CF8); m.write(struct.pack('<2f', FPV, FPYV))
    m.seek(0xA318F0); m.write(struct.pack('<2f', kx, ky))
    kf = math.tan(fov / 2) / math.tan((1 / r + 0.75) * 0.25)   # camera fov change (FOV option), 1 when off
    m.seek(0xA317B0); m.write(struct.pack('<f', float(os.environ.get('ARROWK', kf * kf))))   # aim arrows size
    m.seek(0xA317B8); m.write(struct.pack('<2f', float(os.environ.get('CURKX', r / (16 / 9) * kf)), float(os.environ.get('CURKY', kf))))   # aim cursor
    m.seek(0xA317C0); m.write(struct.pack('<2f', float(os.environ.get('AIMKX', kx)), float(os.environ.get('AIMKY', ky))))
    fov_game = (1 / r + 0.75) * 0.5
    m.seek(0xA317C8); m.write(struct.pack('<f', 1.0))   # prompts follow the camera by themselves (tested with FOV 1.4)
    m.seek(KH); m.write(struct.pack('<2f', ky, ky if KPV is None else KPV)); m.seek(DI); m.write(struct.pack('<f', DIV))
    for s, o, cv, code, hook in patches:
        cur = rd(s, len(hook))
        if cur == hook: m.seek(cv); m.write(code); print(hex(s), 'cave rewritten'); continue
        if rd(s, len(o)) != o and cur[:1] != b'\xe9': print(hex(s), 'unexpected bytes', cur.hex()); continue
        m.seek(cv); m.write(code); m.seek(s); m.write(hook); print(hex(s), 'hooked')
finally: os.kill(pid, signal.SIGCONT)
