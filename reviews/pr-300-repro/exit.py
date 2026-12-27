#!/usr/bin/env python3
"""The editor cannot go on: does it keep the crash journals?
usage: exit.py HOMEROS poll|resize|sync"""
import os, sys, time, tempfile, fcntl, termios, struct, subprocess, glob
sys.path.insert(0, "tests")
from ptyrun import spawn, drain
binary, how = sys.argv[1], sys.argv[2]
d = tempfile.mkdtemp(); a = os.path.join(d, "a.txt"); b = os.path.join(d, "b.txt")
st = os.path.join(d, "state"); os.environ["XDG_STATE_HOME"] = st
trig = os.path.join(d, "trigger"); os.environ["FAILPOLL"] = trig
argv = [binary, "-t", a]
if how == "poll": os.environ["LD_PRELOAD"] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "shim.so")
if how == "sync": argv = ["/usr/bin/strace", "-f", "-e", "trace=fdatasync,fsync", "-o", os.path.join(d, "trace")] + argv
pid, fd = spawn(argv); drain(fd, 1.5)
os.write(fd, b"ione\x1b"); drain(fd, 0.2)
os.write(fd, (":e %s\r" % b).encode()); drain(fd, 0.2)
os.write(fd, b"itwo\x1b"); drain(fd, 3.0 if how == "sync" else 0.3)
os.environ.pop("LD_PRELOAD", None)
if how == "sync":
    t = open(os.path.join(d, "trace")).read()
    print("%s: 3 s after editing two buffers: %d fdatasync calls on %d files" % (binary, t.count("fdatasync("), len({l.split("fdatasync(")[1].split(")")[0] for l in t.splitlines() if "fdatasync(" in l})))
    os.kill(pid, 9); sys.exit(0)
if how == "poll": open(trig, "w").close(); os.write(fd, b"j")
else: fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 65535, 65535, 0, 0))
end = time.time() + 5; s = None
while time.time() < end and s is None:
    drain(fd, 0.1)
    p, w = os.waitpid(pid, os.WNOHANG)
    if p: s = w
if s is None: os.kill(pid, 9); os.waitpid(pid, 0); print(binary, how, "still running after 5 s"); sys.exit(1)
if how == "poll": os.unlink(trig)
left = [f for f in glob.glob(st + "/**", recursive=True) if os.path.isfile(f) and os.path.getsize(f)]
got = []
for f in (a, b):
    pid, fd = spawn([binary, "-t", f]); os.write(fd, b":wq\r"); drain(fd, 1.0)
    try: os.kill(pid, 9)
    except ProcessLookupError: pass
    os.waitpid(pid, 0)
    got.append(open(f).read() if os.path.exists(f) else None)
print("%s %s: exit status %d, %d journal files left, after reopening and :wq the files hold %r" % (binary, how, os.waitstatus_to_exitcode(s), len(left), got))
