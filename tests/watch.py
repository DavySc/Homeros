#!/usr/bin/env python3
"""A file changed outside while the editor waits for a key, through main.c in
a pty: a buffer without changes shows it at once ('autoread', Davy
2026-12-04, as Neovim's buf_check_timestamp() reloads), for a file given at
start and for one opened from the start screen (Find File), which buf_load
watches the same way; one with changes keeps them and the first edit after
warns W11.  The loss this catches (no fd
watched, so nothing reads the change) passed every other check.  The file
manager's buffer shows a file made in its directory.  A key the git window
holds costs no processor time.
usage: watch.py HOMEROS_BINARY; exit 1 on failure"""
import os, signal, subprocess, sys, tempfile
from ptyrun import spawn, drain
binary = os.path.abspath(sys.argv[1])
d = tempfile.mkdtemp()
os.chdir(d)
bad = 0
# each case its own file and state: a killed editor's crash journal would
# make the next one's recovery warn W11 with no outside write (review of PR 120)
for how, name, args, keys in (("given at start", "a.txt", ["a.txt"], []), ("opened from the start screen", "b.txt", [], [b"f", b"b.txt", b"\r"]),
                              ("with changes", "c.txt", ["c.txt"], [b"x"])):
    os.environ["XDG_STATE_HOME"] = os.path.join(d, name + ".state")
    os.environ["XDG_DATA_HOME"] = os.path.join(d, name + ".data")
    open(name, "w").write("hello\n")
    pid, fd = spawn([binary, "-t"] + args)
    for k in keys + [b"j"]:   # the picker opens, lists, then takes the name
        os.write(fd, k)
        drain(fd, 0.5)
    with open(name, "a") as f: f.write("outside\n")
    shown = b"outside" in drain(fd, 0.8)
    os.write(fd, b"x")
    out = drain(fd, 1.0)
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0)
    want = (False, True) if how == "with changes" else (True, False)
    ok = (shown, b"W11" in out) == want
    print("watch: a file %s, changed outside while idle: %s, the next edit %s W11" % (how, "shown" if shown else "not shown", "warns" if b"W11" in out else "does not warn") + ("" if ok else "  WRONG"))
    bad += not ok
# the file manager's buffer (SPC e) on a directory no open file watches:
# a file made there while idle shows (oil's watch_for_changes)
os.environ["XDG_STATE_HOME"] = os.environ["XDG_DATA_HOME"] = os.path.join(d, "oil.state")
os.makedirs("oil"); os.chdir("oil")
pid, fd = spawn([binary, "-t"])
for k in [b" ", b"e"]:
    os.write(fd, k)
    drain(fd, 0.5)
open("zqnew.txt", "w").close()
out = drain(fd, 1.0)
os.kill(pid, signal.SIGKILL)
os.waitpid(pid, 0)
ok = b"zqnew.txt" in out
print("watch: a file made in the file manager's directory while idle %s" % ("shows" if ok else "does NOT show"))
bad += not ok
# a disk that refuses the crash journal says so by itself, a second after
# the change (E297; Davy, 2026-12-23: every change that is not safe says it)
os.environ["XDG_STATE_HOME"] = os.environ["XDG_DATA_HOME"] = os.path.join(d, "eio.state")
open("eio.c", "w").write("#include <errno.h>\nint fdatasync(int fd) { (void)fd; errno = EIO; return -1; }\n")
subprocess.run(["gcc", "-shared", "-fPIC", "-o", os.path.join(d, "eio.so"), "eio.c"], check=True)
os.environ["LD_PRELOAD"] = os.path.join(d, "eio.so")
# the library comes before ASan's runtime, which would refuse to start
os.environ["ASAN_OPTIONS"] = os.environ.get("ASAN_OPTIONS", "") + ":verify_asan_link_order=0"
pid, fd = spawn([binary, "-t", "eio.c"])
for k in [b"x", b"/int\rx"]:   # a search's message in between: the second change says it again
    os.write(fd, k)
    drain(fd, 0.5)
    ok = b"E297" in drain(fd, 1.5)
    print("watch: a change the disk keeps out of the journal %s" % ("says E297" if ok else "says NOTHING"))
    bad += not ok
# and then sleeps until the next change: no processor time while the sync fails
def ticks(): return sum(map(int, open("/proc/%d/stat" % pid).read().rsplit(")", 1)[1].split()[11:13]))
was = ticks()
drain(fd, 1.5)
ok = ticks() - was < 10
print("watch: with the journal refused the editor %s" % ("sleeps" if ok else "SPINS"))
bad += not ok
os.kill(pid, signal.SIGKILL)
os.waitpid(pid, 0)
# s during a fetch waits for its end (git_hold), and the loop sleeps
subprocess.run("""git init -q . && git config protocol.ext.allow always && git config remote.origin.url 'ext::sh -c sleep% 5'
    git config remote.origin.fetch '+refs/heads/*:refs/remotes/origin/*'""", shell=True, check=True)
pid, fd = spawn([binary, "-t", "zqnew.txt"])
for k in [b" gs", b"/zqnew\r", b"fa", b"s"]:
    os.write(fd, k)
    drain(fd, 0.5)
def staged(): return subprocess.run(["git", "diff", "--cached", "--name-only"], capture_output=True).stdout == b"zqnew.txt\n"
was = ticks()
drain(fd, 1.5)
used, early = ticks() - was, staged()
drain(fd, 5)
ok = used < 10 and not early and staged()
os.kill(pid, signal.SIGKILL)
os.waitpid(pid, 0)
print("watch: a key the git window holds during a fetch %s" % ("sleeps with it, then acts" if ok else "SPINS (%d ticks), or acts early or never" % used))
bad += not ok
sys.exit(1 if bad else 0)
