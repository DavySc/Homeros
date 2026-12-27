#!/usr/bin/env python3
"""Variants of a file going away under an unmodified buffer.
usage: var.py HOMEROS CASE; prints the line count :w! writes afterwards"""
import os, sys, time, tempfile, shutil
sys.path.insert(0, os.environ.get("TESTS", "tests"))
from ptyrun import spawn, drain
binary, case = sys.argv[1], sys.argv[2]
d = tempfile.mkdtemp(); sub = os.path.join(d, "sub"); os.mkdir(sub); path = os.path.join(sub, "f.txt")
os.environ["XDG_STATE_HOME"] = os.path.join(d, "state")
open(path, "w").write("".join("line %d\n" % i for i in range(20)))
pid, fd = spawn([binary, "-t", path])
drain(fd, 1.0)
keys = b""
if case == "mvdir": os.rename(sub, sub + "2")
elif case == "rmdir": shutil.rmtree(sub)
elif case == "mv": os.rename(path, path + ".bak")
elif case == "dangling": os.unlink(path); os.symlink("/nonexistent/x", path)
elif case == "trunc": open(path, "w").close()
elif case == "rm-then-make":   # git checkout's way, with a pause a slow disk gives
    os.unlink(path); time.sleep(0.3); open(path, "w").write("new\n")
elif case == "rm-make-empty-then-data":
    os.unlink(path); time.sleep(0.3); f = open(path, "w"); f.flush(); time.sleep(0.3); f.write("new\n"); f.close()
elif case == "edit-rm-undo": os.write(fd, b"ix\x1b"); drain(fd, 0.3); os.unlink(path); drain(fd, 0.5); keys = b"u"
elif case == "rm-e": os.unlink(path); keys = b":e\r"
elif case == "other-buffer":
    os.write(fd, (":e %s/o.txt\r" % d).encode()); drain(fd, 0.5); os.unlink(path); keys = b":b1\r"
out = drain(fd, 1.5)
if keys: os.write(fd, keys); out += drain(fd, 1.0)
if case in ("mvdir", "rmdir"): os.makedirs(sub, exist_ok=True)
os.write(fd, b":w!\r"); out += drain(fd, 1.0)
os.write(fd, b":qa!\r"); drain(fd, 1.0)
try: os.kill(pid, 9)
except ProcessLookupError: pass
os.waitpid(pid, 0)
got = open(path).read() if os.path.exists(path) else None
print("%-26s E211 %-5s W11 %-5s file after :w!: %s" % (case, b"E211" in out, b"W11" in out, "none" if got is None else "%d lines %r" % (got.count("\n"), got[:12])))
