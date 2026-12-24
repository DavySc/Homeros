import os, sys
from h import run
def setup(d):
    os.makedirs("w"); os.chdir("w")
    for n in "abcdefgh": open(n + ".txt", "w").close()
def rm(d):
    for n in "cdefgh": os.remove(n + ".txt")
def add(d):
    open("zz.txt", "w").close()
cases = {
 "baseline": [b" ", b"e", "shot", add, 0.8, "shot"],
 "visual-then-d": [b" ", b"e", b"G", b"V", rm, 0.8, "shot", b"d", 0.5, "shot"],
 "visual-then-y": [b" ", b"e", b"G", b"v", b"$", rm, 0.8, b"y", 0.5, "shot"],
 "visual-up-then-shrink": [b" ", b"e", b"G", b"V", b"k", b"k", rm, 0.8, b"y", b"p", 0.5, "shot"],
 "oppending": [b" ", b"e", b"G", b"d", rm, 0.8, b"d", 0.5, "shot"],
 "insert-unmodified": [b" ", b"e", b"G", b"A", rm, 0.8, b"x", b"y", b"\x1b", 0.5, "shot"],
 "cmdline": [b" ", b"e", b"G", b":", rm, 0.8, b"d\r", 0.5, "shot"],
 "count-pending": [b" ", b"e", b"G", b"5", rm, 0.8, b"k", 0.5, "shot"],
 "search-then-n": [b" ", b"e", b"/h.txt\r", rm, 0.8, b"n", b"N", 0.5, "shot"],
 "marks": [b" ", b"e", b"G", b"ma", b"gg", rm, 0.8, b"'a", b"``", 0.5, "shot"],
 "split-two-wins": [b" ", b"e", b"G", b"\x17v", b"G", rm, 0.8, b"\x17w", b"dd", 0.5, "shot"],
 "undo-after": [b" ", b"e", b"G", b"dd", b"u", rm, 0.8, b"\x12", b"u", 0.5, "shot"],
 "dot-repeat": [b" ", b"e", b"G", b"dd", b"u", rm, 0.8, b".", 0.5, "shot"],
 "jumplist": [b" ", b"e", b"G", b"gg", b"G", rm, 0.8, b"\x0f", b"\x0f", b"\x09", 0.5, "shot"],
 "visual-block": [b" ", b"e", b"G", b"\x16", b"k", b"$", rm, 0.8, b"A", b"q", b"\x1b", 0.5, "shot"],
 "gv": [b" ", b"e", b"G", b"V", b"\x1b", rm, 0.8, b"gv", b"d", 0.5, "shot"],
}
only = sys.argv[1:]
for name, steps in cases.items():
    if only and name not in only: continue
    r = run(setup, steps)
    print("== %s: dead=%s san=%s" % (name, r["dead"], r["san"]))
    if r["san"] or r["dead"] or only:
        raw = r["raw"].decode("utf8", "replace")
        i = raw.find("ERROR"); j = raw.find("runtime error")
        k = min(x for x in (i, j, len(raw)) if x >= 0)
        print(raw[max(0,k-300):k+1500] if (r["san"] or r["dead"]) else "")
        for s in r["shots"]: print(s[:1200]); print("--")
