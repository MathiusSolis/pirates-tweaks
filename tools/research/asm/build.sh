#!/bin/sh
# Assemble the x86 snippets used by hud_live.py (i686 MinGW-w64 binutils).
set -e
cd "$(dirname "$0")"
b() { i686-w64-mingw32-as "$@" -o tmp.o && i686-w64-mingw32-objcopy -O binary -j .text tmp.o "$OUT"; rm -f tmp.o; }
OUT=anim.bin b asm_anim.s
OUT=blend.bin b --defsym Y0=0xA317E8 --defsym INV=0xA317EC --defsym KA=0xA318F0 asm_blend.s
OUT=blend_preview.bin b --defsym Y0=0xA317E0 --defsym INV=0xA317E4 --defsym KA=0xA319F4 asm_blend.s

OUT=hyst.bin b asm_hyst.s
echo ok
