#!/usr/bin/env python3
"""review of PR 299.  damage.py WRITER TRIALS SEED
WRITER (old or new) writes a journal of a 200 kB text and 17 edits, then
crashes.  Each trial damages a copy (cut, bit flip, zeroed 4 kB page, two
32-byte blocks swapped, two words of one lane swapped, the top bit of two
words of one lane flipped) and recovers it with the PR's build.
  old journals: the PR's build must answer exactly as main's build does.
  both: damage inside the base must give no text (never a wrong one)."""
import os, random, struct, subprocess, sys, glob, shutil
W, T, S = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
rnd = random.Random(S)
st = "/tmp/rv-dmg-state"; shutil.rmtree(st, ignore_errors=True); os.makedirs(st)
env = dict(os.environ, XDG_STATE_HOME=st)
f = "/tmp/rv-dmg.txt"
N = 200000
open(f + ".src", "wb").write(bytes(rnd.randrange(256) for _ in range(N)))
subprocess.run(["./" + W, "write", f, f + ".src", "17", str(S)], env=env, check=True)
jn = [p for p in glob.glob(st + "/homeros/journal/*")][0]
J = open(jn, "rb").read()
pl = struct.unpack_from("<Q", J, 8)[0]
b0 = 16 + pl + 32 + 8 + 4 + 8            # where the base's text starts
n = struct.unpack_from("<Q", J, b0 - 8)[0]
bend = b0 + n + 4
print(f"{W}: journal {len(J)} bytes, magic {J[7]}, base text {n} bytes at {b0}, records after {bend}")
def run(who, data):
    open(jn, "wb").write(data)
    try: os.remove(f + ".got")
    except FileNotFoundError: pass
    r = subprocess.run(["./" + who, "read", f, f + ".got"], env=env, capture_output=True)
    return r.stdout, (open(f + ".got", "rb").read() if os.path.exists(f + ".got") else None)
want = open(f + ".want", "rb").read()
assert run("new", J)[1] == want
kinds = ["cut", "bit", "bit-base", "zero", "blocks", "words", "top"]
stats = {k: [0, 0, 0] for k in kinds}   # trials, no text, wrong
for i in range(T):
    k = kinds[i % len(kinds)]; d = bytearray(J); inbase = True
    if k == "cut": at = rnd.randrange(len(J)); d = d[:at]; inbase = at < bend
    elif k == "bit": at = rnd.randrange(len(J)); d[at] ^= 1 << rnd.randrange(8); inbase = at < bend
    elif k == "bit-base": at = b0 + rnd.randrange(n); d[at] ^= 1 << rnd.randrange(8)
    elif k == "zero":
        at = b0 + rnd.randrange(n - 4096); d[at:at + 4096] = bytes(4096)
    elif k == "blocks":
        a, b = rnd.sample(range(n // 32), 2); a = b0 + 32 * a; b = b0 + 32 * b
        d[a:a + 32], d[b:b + 32] = d[b:b + 32], d[a:a + 32]
    elif k == "words":   # same lane, two blocks
        a, b = rnd.sample(range(n // 32), 2); l = rnd.randrange(4); a = b0 + 32 * a + 8 * l; b = b0 + 32 * b + 8 * l
        d[a:a + 8], d[b:b + 8] = d[b:b + 8], d[a:a + 8]
    elif k == "top":
        a, b = rnd.sample(range(n // 32), 2); l = rnd.randrange(4)
        d[b0 + 32 * a + 8 * l + 7] ^= 0x80; d[b0 + 32 * b + 8 * l + 7] ^= 0x80
    out, got = run("new", bytes(d))
    s = stats[k]; s[0] += 1
    if got is None: s[1] += 1
    if inbase and got is not None: s[2] += 1; print("WRONG: text recovered from a damaged base:", k, i)
    if W == "old":
        o2, g2 = run("old", bytes(d))
        if (out, got) != (o2, g2): s[2] += 1; print("DIFFERS from main's build:", k, i, out, o2)
for k in kinds: print(f"  {k:9} {stats[k][0]:5} trials, {stats[k][1]:5} gave no text, {stats[k][2]} wrong")
