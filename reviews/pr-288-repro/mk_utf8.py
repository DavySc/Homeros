# a VARCHAR(8) CCSID 1208 column whose value holds the bytes FF FC (no UTF-8)
import struct, sys
def par(cp, data): return struct.pack(">IH", 6 + len(data), cp) + data
def reply(cls, rc, pars):
    body = b"".join(pars)
    return struct.pack(">IHHII", 40 + len(body), 0, 0xE004, 0, 1) + struct.pack(">HH", 20, 0x2800) + b"\0" * 14 + struct.pack(">Hi", cls, rc) + body
col = bytearray(48); struct.pack_into(">H", col, 2, 448); struct.pack_into(">I", col, 4, 10); struct.pack_into(">H", col, 12, 1208)
fmt = bytearray(16); struct.pack_into(">I", fmt, 4, 1)
val = bytes.fromhex(sys.argv[2])
row = struct.pack(">H", len(val)) + val.ljust(8, b"\0")
blk = bytearray(20); struct.pack_into(">I", blk, 4, 1); struct.pack_into(">HH", blk, 8, 1, 2); struct.pack_into(">I", blk, 16, 10)
open(sys.argv[1], "wb").write(bytes([0, 3]) + reply(0, 0, [par(0x3812, bytes(fmt) + bytes(col))]) + reply(2, 700, [par(0x380E, bytes(blk) + b"\0\0" + row)]))
