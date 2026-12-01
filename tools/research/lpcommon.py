# Shared x86 snippets for the live HUD hooks (LEGO Pirates). All code preserves eax.
import struct
u32 = lambda v: struct.pack('<I', v)
def fm_esp(off, k):   # [esp+off] *= [k]
    return bytes([0xd9, 0x44, 0x24, off, 0xd8, 0x0d]) + u32(k) + bytes([0xd9, 0x5c, 0x24, off])
def fm_esi(off, k):
    return bytes([0xd9, 0x46, off, 0xd8, 0x0d]) + u32(k) + bytes([0xd9, 0x5e, off])
def xs_esp(off, k, d):  # [esp+off] = [esp+off]*[k] + copysign([d], [esp+off])
    o = off + 4
    return (b'\x50' + bytes([0x8b, 0x44, 0x24, o]) + b'\x25' + u32(0x80000000) + b'\x0b\x05' + u32(d) + b'\x50'
            + bytes([0xd9, 0x44, 0x24, o + 4, 0xd8, 0x0d]) + u32(k) + b'\xd8\x04\x24' + bytes([0xd9, 0x5c, 0x24, o + 4])
            + b'\x58\x58')
def xs_esi(off, k, d):
    return (b'\x50' + bytes([0x8b, 0x46, off]) + b'\x25' + u32(0x80000000) + b'\x0b\x05' + u32(d) + b'\x50'
            + bytes([0xd9, 0x46, off, 0xd8, 0x0d]) + u32(k) + b'\xd8\x04\x24' + bytes([0xd9, 0x5e, off]) + b'\x58\x58')

def xs2_esp(off, k, table):  # [esp+off] = [esp+off]*[k] + [table + 4*signbit]  (table: shift for x>=0, shift for x<0, signed)
    o = off + 4
    return (b'\x50' + bytes([0x8b, 0x44, 0x24, o]) + b'\xc1\xe8\x1f' + b'\x8b\x04\x85' + u32(table) + b'\x50'
            + bytes([0xd9, 0x44, 0x24, o + 4, 0xd8, 0x0d]) + u32(k) + b'\xd8\x04\x24' + bytes([0xd9, 0x5c, 0x24, o + 4])
            + b'\x58\x58')
