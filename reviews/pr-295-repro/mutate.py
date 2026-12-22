# mutate.py RECDIR OUTDIR N SEED: N random texts spliced from pieces of the recorded inputs, with tabs, CRLF,
# case flips, dropped and doubled bytes; prints the list
import random, sys, os, glob
rec, out, n, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
random.seed(seed)
texts = [open(f, "rb").read() for f in sorted(glob.glob(rec + "/*.sql"))]
for i in range(n):
    parts = []
    for _ in range(random.randint(1, 4)):
        t = random.choice(texts)
        a = random.randrange(len(t) + 1); b = min(len(t), a + random.randint(1, 400))
        parts.append(t[a:b] if random.random() < .5 else t)
    s = bytearray(random.choice([b"\n", b" ", b"\t", b";\n", b"\ngo\n", b"\r\n"]).join(parts))
    for _ in range(random.randint(0, 6)):
        if not s: break
        p = random.randrange(len(s)); k = random.random()
        if k < .2: s[p:p] = b"\t"
        elif k < .35: s[p:p+1] = b""
        elif k < .5: s[p:p] = s[p:p+1]
        elif k < .7: s[p:p+1] = bytes(s[p:p+1]).swapcase()
        elif k < .8: s = s.replace(b"\n", b"\r\n", random.randint(1, 5))
        elif k < .9: s[p:p] = random.choice([b"(", b")", b"'", b"--", b"/*", b"begin ", b" end ", b",", b"\n\n\n"])
        else: s[p:p] = bytes([random.randrange(256)])
    p = os.path.join(out, "%05d.sql" % i); open(p, "wb").write(s); print(p)
