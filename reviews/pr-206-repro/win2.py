import os, sys
from h import run
def setup(d):
    os.makedirs("w"); os.chdir("w")
    for n in "bcdefgh": open(n + ".txt", "w").close()
    open("../other.txt","w").write("hello\n")
def add(d): open("aaa.txt", "w").close()
# oil in one window with the cursor on g.txt; split, other window edits another file; the file appears; go back
r = run(setup, [b" ", b"e", b"/g.txt\r", b"\x17v", b":e ../other.txt\r", add, 0.8, "shot", b"\x17w", 0.3, "shot"])
print(r["san"], r["dead"]); 
for s in r["shots"]: print("\n".join(l for l in s.split("\n") if not l.startswith("~   "))); print("--")
