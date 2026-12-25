#!/usr/bin/env python3
"""gen.py SEED DIR: a text file and a key file for dd (review of PR 297).
Keys lean on what the PR changed: search, :s, put, case, Visual r, long lines."""
import random, sys, os
seed = int(sys.argv[1]); d = sys.argv[2]; r = random.Random(seed)
ODD = [b"\t", b"\x01", b"\x7f", "e\u0301".encode(), " \u0301".encode(), "漢".encode(), "İ".encode(), "K".encode(), "ſ".encode(),
       b"\xff", b"\xc1\x81", b"\xe0\x81\x81", b"\xf0\x80\x81\x81", b"\xc0\xa0", b"\xe0\x84\xb0", b"\xf0\x82\x84\xaa", b"\xf8\x80\x80\x81\x81", b"\xc1\xab", b"\xc1\xa9", b"\xc4", b"\xe2\x84", "👩‍🚀".encode(), "é".encode(), "\u0600".encode(), b"\r", "ß".encode(), "Σ".encode()]
WORDS = [b"fox", b"Fox", b"FOX", b"the", b"kit", b"KIT", b"if", b"IF", b"sk", b"zz", b"a.b", b"x*y", b"[k]", b"i"]
def line(maxlen):
    n = r.choice([0, 0, 3, 20, 60, 100, 300, 600, 1100, 2500, maxlen]); out = b""
    odd = r.choice([0, 0, 5, 50, 500])
    while len(out) < n:
        x = r.random()
        if odd and r.randrange(odd) == 0: out += r.choice(ODD)
        elif x < .2: out += r.choice(WORDS)
        elif x < .35: out += b" "
        else: out += bytes([32 + r.randrange(95)])
    return out
lines = [line(r.choice([3000, 9000])) for _ in range(r.choice([1, 3, 30, 200]))]
open(os.path.join(d, "t%d.txt" % seed), "wb").write(b"\n".join(lines) + b"\n")
ESC = b"\xff"
PATS = [b"fox", b"Fox", b"the", b"kit", b"k", b"i", b"if", b"sk", b"zz", b"fo\\+x", b"\\<the", b"x\\zsy", b"fox\\c", b"\\cKIT", b"fo\\nx", b"\\(fox\\)\\@<=.", b"a\\.b",
        b"f\\%[ox]", b"\\(fox\\|the\\)", b"fo\\{0,1}x", b"if\\&i.", b"e\\d", b"\\Vx*y", b"[k]", b"x\\n", b"^fox", b"kit$", b"\\%(the\\)\\+", b"\\d\\d", b"th\\@=the", b"I", b"s", b"S", b"A", b" \\+$", b"\\>fox", b"fo", b"x\\=y", b"K", b"kI"]
MOT = [b"w", b"b", b"e", b"$", b"0", b"^", b"j", b"k", b"l", b"h", b"G", b"gg", b"fx", b"tk", b";", b"W", b"}", b"{", b"iw", b"ip", b"3l", b"20l", b"700l", b"2j", b"_", b"n", b"N", b"`a", b"'b"]
def mot(): 
    m = r.choice(MOT)
    return m
def cmd():
    x = r.randrange(40)
    P = r.choice(PATS)
    if x < 5: return r.choice([b"/", b"?"]) + P + b"\r"
    if x < 8: return r.choice([b"n", b"N", b"*", b"#", b"n", b"gn"])
    if x < 11: return b":" + r.choice([b"%", b"", b".,$", b"1,3", b"'<,'>"]) + b"s/" + P + b"/" + r.choice([b"", b"X", b"&&", b"\\r", b"a\\0b", b"fox"]) + b"/" + r.choice([b"", b"g", b"gi", b"gI", b"n", b"ge"]) + b"\r"
    if x < 15: return r.choice([b"gU", b"gu", b"g~"]) + r.choice(MOT[:26] + [b"gU", b"G", b"$", b"ip"])
    if x == 15: return r.choice([b"gUU", b"guu", b"g~~", b"~", b"5~", b"900~"])
    if x < 19: return r.choice([b"v", b"V", b"\x16"]) + b"".join(mot() for _ in range(r.randrange(1, 4))) + r.choice([b"r" + bytes([r.choice(b"x \tK-")]), b"U", b"u", b"~", b"y", b"d", b"p", b"rx", b"r\xc3\xa9", ESC, b"o" + ESC, b"c" + ESC, b"J", b"r\r"])
    if x < 22: return r.choice([b"yy", b"yw", b"y$", b"yG", b"yip", b"3yy", b"ygg", b"yj", b"dd", b"dw", b"x", b"D", b"\"ayy", b"\"Ayw", b"yl"])
    if x < 26: return r.choice([b"", b"2", b"3"]) + r.choice([b"p", b"P", b"gp", b"gP", b"\"ap", b"\"aP", b"]p"])
    if x < 28: return r.choice([b"u", b"\x12", b"u", b".", b"U"])
    if x < 30: return r.choice([b"ma", b"mb", b"`a", b"'b", b"``", b"`[", b"`]", b"`<", b"`>", b"gv" + ESC, b"g;", b"\x0f"])
    if x < 32: return r.choice([b"\xfe", b"\xfe", b"\xfd", b":sp\r", b"\x17w", b":noh\r"])
    if x < 33: return r.choice([b"zl", b"zh", b"20zl", b"zL", b"zH", b"zs", b"ze", b"\x05", b"\x19", b"\x04", b"\x15", b"zz"])
    if x < 35: return r.choice([b"i", b"a", b"A", b"I", b"o", b"O", b"cw", b"R"]) + r.choice([b"fox", b"K", "é".encode(), b"\t", b"x\ry", b"", b" the ", b"\x17", b"\x7f"]) + ESC
    if x < 36: return r.choice([b"J", b"gJ", b">>", b"<<", b"xp", b"ddp", b"yyP", b"r" + bytes([r.choice(b"xK ")]), b"3rz"])
    if x < 37: return b":" + r.choice([b"g/" + P + b"/d", b"g/" + P + b"/s/o/0/", b"v/" + P + b"/normal gUU", b"%d", b"1", b"$", b"noh", b"2,4y", b"3pu", b"t.", b"m0"]) + b"\r"
    return mot()
keys = b"".join(cmd() for _ in range(int(sys.argv[3]) if len(sys.argv) > 3 else 150))
open(os.path.join(d, "k%d.bin" % seed), "wb").write(keys)
