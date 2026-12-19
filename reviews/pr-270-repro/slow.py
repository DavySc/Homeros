# a file that is read slowly: python3 slow.py OUT FILES DIRS. A DWARF 5 line table with FILES files, each in directory
# DIRS - 1 of a directory table that has no format (so DIRS entries of no bytes), and one row per file.
import struct, sys
from elf import elf
out, F, N = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
def uleb(v):
    o = b''
    while True:
        b = v & 0x7f; v >>= 7
        o += bytes([b | (0x80 if v else 0)])
        if not v: return o
abbrev = bytes([1, 0x11, 0, 0x10, 0x17, 0, 0, 0])
die = bytes([1]) + struct.pack('<I', 0)
info = struct.pack('<IHIB', 7 + len(die), 4, 0, 8) + die
tables = bytes([0]) + uleb(N) + bytes([2, 1, 0x08, 2, 0x0f]) + uleb(F) + b''.join(b'a\0' + uleb(N - 1) for _ in range(F))
head = bytes([1, 1, 1, 0xfb, 14, 13]) + bytes([0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1]) + tables
prog = bytes([0, 9, 2]) + struct.pack('<Q', 0x1000) + b''.join(bytes([4]) + uleb(f) + bytes([1, 2, 1]) for f in range(F)) + bytes([0, 1, 1]) + bytes(N)
body = struct.pack('<HBBI', 5, 8, 0, len(head)) + head + prog
open(out, 'wb').write(elf({'.debug_info': info, '.debug_abbrev': abbrev, '.debug_line': struct.pack('<I', len(body)) + body}))
