# a fuzz_sql_db2 input: a prepare's reply describing one INTEGER column, then a
# fetch's reply whose row block says 0xFFFFFFFF rows of 0xFFFFFFFF bytes
import struct, sys
def par(cp, data): return struct.pack(">IH", 6 + len(data), cp) + data
def reply(cls, rc, pars):
    body = b"".join(pars)
    h = struct.pack(">IHHII", 40 + len(body), 0, 0xE004, 0, 1) + struct.pack(">HH", 20, 0x2800)
    t = struct.pack(">IIHHHi", 0, 0, 0, 0, cls, rc)[:20]
    t = b"\0" * 14 + struct.pack(">Hi", cls, rc)
    return h + t + body
col = bytearray(48); struct.pack_into(">H", col, 2, 496); struct.pack_into(">I", col, 4, 4)
fmt = bytearray(16); struct.pack_into(">I", fmt, 4, 1)
nr, size = int(sys.argv[2], 0), int(sys.argv[3], 0)
blk = bytearray(20); struct.pack_into(">I", blk, 4, nr); struct.pack_into(">HH", blk, 8, 1, 2); struct.pack_into(">I", blk, 16, size)
open(sys.argv[1], "wb").write(bytes([0, 3]) + reply(0, 0, [par(0x3812, bytes(fmt) + bytes(col))]) + reply(0, 0, [par(0x380E, bytes(blk))]))
