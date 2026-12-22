# files that make the reader recurse once per byte or per unit: python3 deep.py OUTDIR
import struct, sys
from elf import elf
out = sys.argv[1]
# units of a version not known, 6 bytes each
open(out + '/units', 'wb').write(elf({'.debug_info': struct.pack('<IH', 2, 0) * 2000000}))
# one entry whose attribute has DW_FORM_indirect, and whose value names DW_FORM_indirect again, 8 million times
abbrev = bytes([1, 0x11, 0, 3, 0x16, 0, 0, 0])
die = bytes([1]) + b'\x16' * 8000000 + b'\x0b\x00'
info = struct.pack('<IHIB', 7 + len(die), 4, 0, 8) + die
open(out + '/indirect', 'wb').write(elf({'.debug_info': info, '.debug_abbrev': abbrev}))
