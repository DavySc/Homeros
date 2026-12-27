#!/usr/bin/env python3
"""Two editors started at the same moment after a crash, each with its own
file, both files with unsaved text left (PR 352's known limit: a start holds
each journal's lock while it reads it).  Counts the trials in which an editor
says E303 for its own file, which then shows the disk's text without what the
crash left.
usage: two.py HOMEROS TRIALS [SIZE]"""
import os, pty, select, shutil, signal, subprocess, sys, tempfile, time
binary, trials = os.path.abspath(sys.argv[1]), int(sys.argv[2])
size = int(sys.argv[3]) if len(sys.argv) > 3 else 0
d = tempfile.mkdtemp()
state, keep = d + "/state", d + "/keep"
env = dict(os.environ, HOME=d, XDG_STATE_HOME=state, XDG_CONFIG_HOME=d + "/c", XDG_DATA_HOME=d + "/d", XDG_CACHE_HOME=d + "/k", TERM="xterm-256color")
env.pop("WAYLAND_DISPLAY", None)
def start(name):
    pid, fd = pty.fork()
    if not pid:
        os.chdir(d)
        os.execve(binary, [binary, "-t", name], env)
    return pid, fd
def read(fd, secs, until=None):
    out, end = b"", time.time() + secs
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            try: out += os.read(fd, 65536)
            except OSError: break
            if until and until in out: break
    return out
def end(pid, fd):
    os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0); os.close(fd)
names = ["a.txt", "b.txt"]
for n in names:
    open(d + "/" + n, "w").write("on disk\n" + "x" * 70 + "\n" * 1 + ("line of text\n" * (size // 13)))
    pid, fd = start(n)
    read(fd, 5, b"on disk")
    os.write(fd, b"Inot saved, \x1b")
    read(fd, 5, b"not saved")
    time.sleep(0.3)
    end(pid, fd)
shutil.copytree(state, keep)
e303 = lost = 0
for t in range(trials):
    shutil.rmtree(state); shutil.copytree(keep, state)
    ps = [start(n) for n in names]
    outs = [read(fd, 1.0) for _, fd in ps]
    bad = [b"E303" in o for o in outs]
    e303 += any(bad)
    lost += sum(1 for o, b in zip(outs, bad) if b and b"not saved" not in o)
    for p in ps: end(*p)
print("%d trials of two editors started together, journals of %d bytes: E303 in %d, the unsaved text not shown in %d" % (trials, os.path.getsize(os.path.join(keep, "homeros/journal", os.listdir(keep + "/homeros/journal")[0])), e303, lost))
shutil.rmtree(d)
