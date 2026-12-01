.intel_syntax noprefix
.text
anim:
    push eax
    fld dword ptr [esp+0x14]
    fsub dword ptr [esi+0x1c]
    fld dword ptr [esi+0x20]
    fsub dword ptr [esi+0x1c]
    fdivp st(1), st
    lea ecx, [esi+0x18]
    lea edx, [esi+0x20]
    call map
    fmul st, st(1)
    fld1
    fsub st, st(2)
    lea ecx, [esi+0x14]
    lea edx, [esi+0x1c]
    call map
    fmulp st(1), st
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
    jmp done
map:
    fld dword ptr [edx]
    fabs
    fcomp dword ptr ds:0xA317F0
    fnstsw ax
    test ah, 0x41
    jnz grid
    fld dword ptr [ecx]
    fmul dword ptr ds:0xA319F4
    mov eax, [ecx]
    and eax, 0x80000000
    or eax, dword ptr ds:0xA319EC
    push eax
    fadd dword ptr [esp]
    add esp, 4
    ret
grid:
    fld dword ptr [ecx]
    fmul dword ptr ds:0xA318F0
    ret
done:
