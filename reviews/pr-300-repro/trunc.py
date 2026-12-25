#!/usr/bin/env python3
"""A file deleted on disk under an unmodified buffer: is its text kept?
usage: del.py HOMEROS LINES [undo]   prints what :w! writes afterwards"""
import os, sys, time, tempfile
sys.path.insert(0, os.environ.get("TESTS", "tests"))
from ptyrun import spawn, drain
binary, lines = sys.argv[1], int(sys.argv[2])
d = tempfile.mkdtemp(); path = os.path.join(d, "f.txt")
os.environ["XDG_STATE_HOME"] = os.path.join(d, "state")
open(path, "w").write("".join("line %d\n" % i for i in range(lines)))
pid, fd = spawn([binary, "-t", path])
drain(fd, 1.0)
open(path, "w").close()
out = drain(fd, 1.5)
if "undo" in sys.argv: os.write(fd, b"u"); drain(fd, 0.5)
os.write(fd, b":w!\r"); drain(fd, 1.0)
os.write(fd, b":qa!\r"); tail = drain(fd, 1.0); os.kill(pid, 9); os.waitpid(pid, 0)
got = open(path).read() if os.path.exists(path) else None
print("%s lines=%d%s: E211 shown %s; after :w! the file has %s lines" % (binary, lines, " +u" if "undo" in sys.argv else "", b"E211" in out if isinstance(out, bytes) else "E211" in str(out), "no file" if got is None else got.count("\n")))
