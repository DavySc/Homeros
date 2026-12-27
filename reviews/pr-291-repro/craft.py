#!/usr/bin/env python3
"""Makes images for tests/fuzz_debug_unwind.c: a minimal ELF whose .eh_frame holds one CIE and one FDE.
usage: craft.py KIND OUT   (KIND: ok, reg, zlen, small)"""
import struct, sys

def uleb(v):
    out = b''
    while True:
        b = v & 0x7f; v >>= 7
        out += bytes([b | (0x80 if v else 0)])
        if not v: return out

def image(kind):
    size = 0x400
    img = bytearray(size)
    HDR, EH = 0x200, 0x220
    # ELF header: two program headers at 0x40
    img[0:5] = b'\x7fELF\x02'
    struct.pack_into('<Q', img, 0x20, 0x40)
    struct.pack_into('<H', img, 0x36, 56)
    struct.pack_into('<H', img, 0x38, 2)
    struct.pack_into('<IIQQQQQQ', img, 0x40, 1, 5, 0, 0, 0, size, size, 0x1000)            # PT_LOAD
    struct.pack_into('<IIQQQQQQ', img, 0x78, 0x6474e550, 4, HDR, HDR, HDR, 12, 12, 4)     # PT_GNU_EH_FRAME
    # .eh_frame_hdr: version 1, eh_frame_ptr pcrel sdata4, no table
    img[HDR:HDR + 4] = bytes([1, 0x1b, 0xff, 0xff])
    struct.pack_into('<i', img, HDR + 4, EH - (HDR + 4))
    zlen = uleb(2**64 - 0x1000) if kind == 'zlen' else uleb(1)
    cie = struct.pack('<I', 0) + b'\x01zR\x00' + uleb(1) + b'\x78' + b'\x10' + zlen + b'\x1b' + b'\x0c\x07\x08\x90\x01'
    cie = struct.pack('<I', len(cie)) + cie
    prog = b''
    if kind == 'reg': prog = b'\x09' + uleb(3) + uleb(2**63)       # DW_CFA_register: rbx is in a register no machine has
    fde_at = EH + len(cie)
    begin = 0x100
    body = struct.pack('<I', fde_at + 4 - EH) + struct.pack('<i', begin - (fde_at + 8)) + struct.pack('<I', 0x80) + uleb(0) + prog
    fde = struct.pack('<I', len(body)) + body
    img[EH:EH + len(cie) + len(fde)] = cie + fde
    return struct.pack('<QQ', 0x110, 0x300) + bytes(img)

open(sys.argv[2], 'wb').write(image(sys.argv[1]))
