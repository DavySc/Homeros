# N random DECFLOAT(16) and DECFLOAT(34) values as one fetch block each (after a
# prepare's reply), and what Python's decimal prints for them (to-scientific-string)
import struct, sys, random, decimal
def par(cp, data): return struct.pack(">IH", 6 + len(data), cp) + data
def reply(cls, rc, pars):
    body = b"".join(pars)
    return struct.pack(">IHHII", 40 + len(body), 0, 0xE004, 0, 1) + struct.pack(">HH", 20, 0x2800) + b"\0" * 14 + struct.pack(">Hi", cls, rc) + body
def dpd(a, b, c):   # IEEE 754-2008 table 3.4, from the digits' large/small pattern
    A, B, C = a >= 8, b >= 8, c >= 8
    a3, b3, c3 = a & 7, b & 7, c & 7; a0, b0, c0 = a & 1, b & 1, c & 1
    if not A and not B and not C: return a3 << 7 | b3 << 4 | c3
    if not A and not B and C: return a3 << 7 | b3 << 4 | 0b1000 | c0
    if not A and B and not C: return a3 << 7 | (c3 >> 1) << 5 | b0 << 4 | 0b1010 | c0
    if A and not B and not C: return (c3 >> 1) << 8 | a0 << 7 | b3 << 4 | 0b1100 | c0
    if A and B and not C: return (c3 >> 1) << 8 | a0 << 7 | b0 << 4 | 0b1110 | c0
    if A and not B and C: return (b3 >> 1) << 8 | a0 << 7 | 0b01 << 5 | b0 << 4 | 0b1110 | c0
    if not A and B and C: return a3 << 7 | 0b10 << 5 | b0 << 4 | 0b1110 | c0
    return a0 << 7 | 0b11 << 5 | b0 << 4 | 0b1110 | c0
def enc(sign, digits, exp, n):   # digits: 16 or 34 of them
    ec, bias = (8, 398) if n == 8 else (12, 6176)
    e = exp + bias; msd = digits[0]; hi = e >> ec
    g = (hi << 3 | msd) if msd < 8 else (0b11000 | hi << 1 | (msd - 8))
    v = sign << 5 | g
    v = v << ec | (e & ((1 << ec) - 1))
    for i in range(1, len(digits), 3): v = v << 10 | dpd(*digits[i:i + 3])
    return v.to_bytes(n, "big")
random.seed(int(sys.argv[3])); N = int(sys.argv[2]); out = []; exp = []
for n, nd, emin, emax in ((8, 16, -398, 369), (16, 34, -6176, 6111)):
    col = bytearray(48); struct.pack_into(">H", col, 2, 996); struct.pack_into(">I", col, 4, n)
    fmt = bytearray(16); struct.pack_into(">I", fmt, 4, 1)
    rows = b""
    for _ in range(N):
        k = random.choice((1, 2, 5, nd - 1, nd)); ds = [0] * (nd - k) + [random.randrange(10) for _ in range(k)]
        if random.random() < 0.05: ds = [0] * nd
        e = random.choice((0, -1, -2, -k, -k - 3, -k - 6, -k - 7, 3, random.randint(emin, emax))); e = max(emin, min(emax, e)); s = random.randrange(2)
        rows += enc(s, ds, e, n)
        exp.append(str(decimal.Decimal((s, tuple(ds), e))).upper())
    blk = bytearray(20); struct.pack_into(">I", blk, 4, N); struct.pack_into(">HH", blk, 8, 1, 2); struct.pack_into(">I", blk, 16, n)
    out.append(bytes([0, 3]) + reply(0, 0, [par(0x3812, bytes(fmt) + bytes(col))]) + reply(2, 700, [par(0x380E, bytes(blk) + b"\0\0" * N + rows)]))
open(sys.argv[1] + ".16", "wb").write(out[0]); open(sys.argv[1] + ".34", "wb").write(out[1]); open(sys.argv[1] + ".expect", "w").write("\n".join(exp) + "\n")
