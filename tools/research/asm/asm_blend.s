.intel_syntax noprefix
.text
# FUN_007c4350 entry (eax saved): x [esp+0x10], y [esp+0x14], size [esp+0x1c].
# Free play selection lineup / fly to HUD (ret 0x450A0D): x mapping blends from the grid mapping (x*Kx, at the lineup
# height y0 = -0.19) to the HUD portrait mapping (Ky*x + copysign(shift, x), at y = 0.745) by w = clamp((y-y0)/0.935).
blend:
    push eax
    fld dword ptr [esp+0x14]
    fsub dword ptr ds:Y0
    fmul dword ptr ds:INV
    fldz
    fcomip st, st(1)
    jbe 1f
    fstp st(0)
    fldz
1:  fld1
    fcomip st, st(1)
    jae 2f
    fstp st(0)
    fld1
2:  fld dword ptr [esp+0x10]
    fmul dword ptr ds:KA
    fld dword ptr [esp+0x10]
    fmul dword ptr ds:0xA319F4
    mov eax, [esp+0x10]
    and eax, 0x80000000
    or eax, dword ptr ds:0xA319EC
    push eax
    fadd dword ptr [esp]
    add esp, 4
    fsub st, st(1)
    fmul st, st(2)
    faddp st(1), st
    fstp dword ptr [esp+0x10]
    fstp st(0)
    fld dword ptr [esp+0x14]
    fmul dword ptr ds:0xA319F4
    fstp dword ptr [esp+0x14]
    fld dword ptr [esp+0x1c]
    fmul dword ptr ds:0xA319F0
    fstp dword ptr [esp+0x1c]
    pop eax
