.intel_syntax noprefix
.text
# Hook at 0x7328A4 (inside the exit list loop of FUN_00732620, entry being filled at esi-0x20, distance at esi-0x1C).
# The distance of the exit whose area is being preloaded ([0xF76548]) or already sits in the spare area buffer
# (the one of [0xF766F0] / +0x580 that is not the current area [0xF76554], flags +4 bit 2, id +8) is multiplied by
# the factor at 0xA31FE0. Back to 0x7328AB. [0xF766F0] can be 0 (no buffers yet): skip then.
hyst:
    mov [esi-0x10], eax
    mov eax, [esp+0x30]
    cmp eax, dword ptr ds:0xF76548
    je fav
    push ecx
    mov ecx, dword ptr ds:0xF766F0
    test ecx, ecx
    jz 2f
    cmp ecx, dword ptr ds:0xF76554
    jne 1f
    add ecx, 0x580
1:  test byte ptr [ecx+4], 2
    jz 2f
    cmp eax, [ecx+8]
    pop ecx
    jne done
    jmp fav
2:  pop ecx
    jmp done
fav:
    fld dword ptr [esi-0x1c]
    fmul dword ptr ds:0xA31FE0
    fstp dword ptr [esi-0x1c]
done:
