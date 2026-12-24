import os, sys, shutil
from h import run
def setup(d):
    os.makedirs("w/sub"); os.chdir("w")
    for n in "abcd": open(n + ".txt", "w").close()
def add(d): open("zz.txt", "w").close()
def rmdir(d): os.chdir(d); shutil.rmtree(d + "/w")
def mv(d): os.chdir(d); os.rename("w", "w2"); open("w2/after-move.txt", "w").close()
def noperm(d): os.chmod(d + "/w", 0)
cases = {
 "dd then outside add (edit kept)": [b" ", b"e", b"G", b"dd", add, 0.8, "shot"],
 "dd, u, outside add, then redo": [b" ", b"e", b"G", b"dd", b"u", add, 0.8, b"\x12", 0.3, "shot"],
 "confirm float open, outside add, then y": [b" ", b"e", b"G", b"dd", b":w\r", add, 0.8, "shot", b"y", 0.8, "shot"],
 "directory removed": [b" ", b"e", rmdir, 0.8, "shot"],
 "directory renamed, file added in it": [b" ", b"e", mv, 0.8, "shot"],
 "rename by oil then outside add": [b" ", b"e", b"/b.txt\r", b"cwq", b"\x1b", b":w\r", b"y", 0.5, add, 0.8, "shot"],
}
for name, steps in cases.items():
    r = run(setup, steps)
    print("== %s: dead=%s san=%s" % (name, r["dead"], r["san"]))
    for s in r["shots"]: print("\n".join(l for l in s.split("\n") if l.strip() and l.strip() != "~")); print("--")
