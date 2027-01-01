#!/usr/bin/env python3
"""Review probes for PR 385.  usage: live.py BINARY CASE; prints one line.
Cases: ign (SIGHUP ignored, terminal closed), winch (200 resizes, no key),
esc (Esc then close at once), paste (1 MB paste then close), dfl."""
import os, sys, time, signal, tempfile, pty, select
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "t"))
binary, case = sys.argv[1], sys.argv[2]
def spawn(argv):
    pid, fd = pty.fork()
    if pid == 0: os.execv(argv[0], argv)
    select.select([fd], [], [], 5); time.sleep(0.5)
    return pid, fd
def drain(fd, t):
    out, end = b"", time.time() + t
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            try: out += os.read(fd, 65536)
            except OSError: break
    return out
def cpu(pid):
    f = open("/proc/%d/stat" % pid).read().rsplit(")", 1)[1].split()
    return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")
def wait(pid, t):
    end = time.time() + t
    while time.time() < end:
        p, s = os.waitpid(pid, os.WNOHANG)
        if p: return os.waitstatus_to_exitcode(s)
        time.sleep(0.02)
    return None
d = tempfile.mkdtemp(); path = os.path.join(d, "f"); open(path, "w").close()
os.environ["XDG_STATE_HOME"] = os.path.join(d, "state")
os.environ["ASAN_OPTIONS"] = "log_path=%s/asan" % d
if case != "dfl": signal.signal(signal.SIGHUP, signal.SIG_IGN)
pid, fd = spawn([binary, "-t", path])
ign = open("/proc/%d/status" % pid).read().split("SigIgn:")[1].split()[0]
if case == "winch":
    import fcntl, termios, struct
    for i in range(200):
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 20 + i % 30, 60 + i % 50, 0, 0)); drain(fd, 0.01)
    alive = wait(pid, 0.5) is None
    os.write(fd, b"ihello\x1b:wq\r"); drain(fd, 1.0); st = wait(pid, 3)
    print("winch: alive after 200 resizes %s; exit %s; file %r" % (alive, st, open(path).read())); sys.exit(0)
if case == "esc": os.write(fd, b"ihello\x1b")
elif case == "paste":
    data = b"\x1b[200~" + b"abcdefghi\n" * 100000 + b"\x1b[201~"
    os.write(fd, b"i"); drain(fd, 0.2)
    off = 0
    while off < len(data):
        off += os.write(fd, data[off:off + 4096]); drain(fd, 0)
else: os.write(fd, b"ihello\x1b"); drain(fd, 1.0)
c0 = cpu(pid); t0 = time.time()
os.close(fd)
st = wait(pid, 3 if case != "paste" else 20)
if st is None:
    c1 = cpu(pid); os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
    print("%s: STILL RUNNING after 3 s, %.2f s of CPU since the hang-up (SigIgn %s)" % (case, c1 - c0, ign)); sys.exit(0)
dt = time.time() - t0
asan = [f for f in os.listdir(d) if f.startswith("asan")]
pid, fd = spawn([binary, "-t", path]); os.write(fd, b":wq\r"); drain(fd, 1.5 if case != "paste" else 6); wait(pid, 5)
got = open(path).read()
print("%s: exit %s after %.2f s (SigIgn %s); sanitizer reports %d; reopened file holds %d bytes %r" % (case, st, dt, ign, len(asan), len(got), got[:12]))
