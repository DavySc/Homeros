#!/usr/bin/env python3
"""A journal waits to be recovered; the editor is started where it cannot
open a terminal or window.  Is the journal still there afterwards?
usage: start.py HOMEROS notty|nowayland"""
import os, sys, time, tempfile, subprocess, glob
sys.path.insert(0, "tests")
from ptyrun import spawn, drain
binary, how = sys.argv[1], sys.argv[2]
d = tempfile.mkdtemp(); a = os.path.join(d, "a.txt")
st = os.path.join(d, "state"); os.environ["XDG_STATE_HOME"] = st
pid, fd = spawn([binary, "-t", a]); drain(fd, 1.0)
os.write(fd, b"ione\x1b"); drain(fd, 1.5)
os.kill(pid, 9); os.waitpid(pid, 0)          # the crash
js = lambda: [f for f in glob.glob(st + "/**", recursive=True) if os.path.isfile(f) and os.path.getsize(f)]
before = len(js())
env = dict(os.environ)
if how == "notty": r = subprocess.run([binary, "-t", a], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
else:
    env["WAYLAND_DISPLAY"] = "no-such-socket"; env["XDG_RUNTIME_DIR"] = d
    r = subprocess.run([binary, a], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
after = len(js())
pid, fd = spawn([binary, "-t", a]); os.write(fd, b":wq\r"); drain(fd, 1.0)
try: os.kill(pid, 9)
except ProcessLookupError: pass
os.waitpid(pid, 0)
print("%s %s: journals before %d; start said %r (exit %d); journals after %d; reopened and :wq: file holds %r" % (binary, how, before, r.stderr.decode().strip(), r.returncode, after, open(a).read() if os.path.exists(a) else None))
