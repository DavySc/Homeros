#!/usr/bin/env python3
"""The file is written, and deleted between the editor's look (stat) and
its read (open).  usage: race.py HOMEROS LINES"""
import os, sys, time, tempfile
sys.path.insert(0, "tests")
from ptyrun import spawn, drain
binary, lines = sys.argv[1], int(sys.argv[2])
d = tempfile.mkdtemp(); path = os.path.join(d, "f.txt"); go = os.path.join(d, "go")
os.environ["XDG_STATE_HOME"] = os.path.join(d, "state")
os.environ["RACEFILE"] = path; os.environ["RACEGO"] = go
os.environ["LD_PRELOAD"] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "race.so")
open(path, "w").write("".join("line %d\n" % i for i in range(lines)))
pid, fd = spawn([binary, "-t", path]); drain(fd, 1.0)
del os.environ["LD_PRELOAD"]
open(go, "w").close()
open(path, "a").write("more\n")          # an outside write; the delete follows at the editor's open
out = drain(fd, 1.5)
os.unlink(go)
os.write(fd, b"u"); drain(fd, 0.5)       # undo, if there is a step
os.write(fd, b":w!\r"); drain(fd, 1.0)
os.write(fd, b":qa!\r"); drain(fd, 1.0)
try: os.kill(pid, 9)
except ProcessLookupError: pass
os.waitpid(pid, 0)
got = open(path).read() if os.path.exists(path) else None
print("%s lines=%d: deleted between look and read: after u and :w! the file has %s" % (binary, lines, "no file" if got is None else "%d lines" % got.count("\n")))
