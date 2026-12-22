# crafts bad ELF files from a fuzz seed (a DWARF 5 program): python3 craft.py SEED OUTDIR
import struct, sys
seed = open(sys.argv[1], 'rb').read(); out = sys.argv[2]
def sections(f):
    shoff, = struct.unpack_from('<Q', f, 0x28); shsize, shnum, shstr = struct.unpack_from('<HHH', f, 0x3a)
    hs = [struct.unpack_from('<IIQQQQIIQQ', f, shoff + i * shsize) for i in range(shnum)]
    stab = hs[shstr]
    return {f[stab[4] + h[0]:f.index(b'\0', stab[4] + h[0])].decode(): (i, h[4], h[5]) for i, h in enumerate(hs)}
s = sections(seed)
at, n = s['.debug_line'][1:]
def uleb(v):
    o = b''
    while True:
        b = v & 0x7f; v >>= 7
        o += bytes([b | (0x80 if v else 0)])
        if not v: return o
# 1 address size 16 in the line header, and a directory format whose form is DW_FORM_addr
b = bytearray(seed)
assert struct.unpack_from('<H', b, at + 4)[0] == 5
b[at + 6] = 16
ops = b[at + 17]                      # opcode_base
fmt = at + 18 + ops - 1               # directory_entry_format_count
assert b[fmt] == 1 and b[fmt + 1] == 1
b[fmt + 2] = 0x01
open(out + '/addrsize', 'wb').write(b)
# 2 an extended opcode whose length wraps back onto itself: 00, uleb(2^64 - 11) is 11 bytes long
b = bytearray(seed)
hl, = struct.unpack_from('<I', b, at + 8)
prog = at + 12 + hl
ext = b'\0' + uleb((1 << 64) - 11)
assert len(ext) == 11 and prog + 11 <= at + n
b[prog:prog + 11] = ext
open(out + '/extwrap', 'wb').write(b)
# 3 a directory table with no format and 2^62 entries
b = bytearray(seed)
tail = bytes([0]) + uleb(1 << 62)
b[fmt:fmt + len(tail)] = tail
open(out + '/dircount', 'wb').write(b)
# 4 the section name table ends inside ".debug_info", at the file's end
b = bytearray(seed)
shoff, = struct.unpack_from('<Q', b, 0x28); shsize, shnum, shstr = struct.unpack_from('<HHH', b, 0x3a)
names = b'\0.debug_info'              # no 0 after it
for i in range(shnum):
    struct.pack_into('<I', b, shoff + i * shsize, 0)
struct.pack_into('<I', b, shoff + s['.debug_info'][0] * shsize, 1)
struct.pack_into('<QQ', b, shoff + shstr * shsize + 24, len(b), len(names))
open(out + '/strtab', 'wb').write(bytes(b) + names)
