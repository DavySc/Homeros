import os, sys
from h import run
def setup(d):
    os.makedirs("w"); os.chdir("w")
    for n in "abcdefgh": open(n + ".txt", "w").close()
def add(d): open("zz.txt", "w").close()
r = run(setup, [b" ", b"e", b"G", b"A", add, 0.8, b"x", b"y", b"\x1b", b":w\r", 0.5, "shot"])
print(r["san"], r["dead"]); print(r["shots"][0])
