#!/usr/bin/env python3
"""usage: drive.py BINARY CWD FILE KEYS... ; each KEYS argument is typed after the screen settles (escapes: \\e Esc, \\r Enter); prints seconds each took to settle"""
import os, sys, time, tempfile
sys.path.insert(0, os.environ.get("HOMEROS_TESTS", "/home/claude/Homeros/tests"))
from ptyrun import spawn, drain
binary, cwd, path = sys.argv[1:4]
os.environ["XDG_STATE_HOME"] = tempfile.mkdtemp()
os.chdir(cwd)
pid, fd = spawn([binary, "-t"] + ([path] if path else []))
drain(fd, 1.5)
for k in sys.argv[4:]:
    k = k.encode().decode("unicode_escape").encode()
    t = time.time(); os.write(fd, k); out = drain(fd, float(os.environ.get("SETTLE", "1.5")))
    if os.environ.get("SHOW"): sys.stdout.write(repr(out[-int(os.environ["SHOW"]):]) + "\n")
os.write(fd, b"\x1b:qa!\r"); drain(fd, 0.5)
try: os.kill(pid, 9)
except OSError: pass
