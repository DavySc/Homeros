"""review of PR 206: key-to-screen time with a hidden oil buffer on a big
directory while another watched directory gets a write every 20 ms (a build).
usage: latency.py BINARY N"""
import os, sys, time, select, pty, tempfile, threading, signal, statistics
binary, n = sys.argv[1], int(sys.argv[2])
d = tempfile.mkdtemp(prefix="rv206lat-"); os.chdir(d)
os.environ["XDG_STATE_HOME"] = d + "/.state"; os.environ["XDG_DATA_HOME"] = d + "/.data"
os.makedirs("big"); os.makedirs("src")
for i in range(n): open("big/f%06d.o" % i, "w").close()
open("src/a.c", "w").write("int x;\n" * 200)
pid, fd = pty.fork()
if pid == 0: os.execv(binary, [binary, "-t", "big/f000000.o"])
def drain(t):
    end = time.time() + t; out = b""
    while time.time() < end:
        if select.select([fd], [], [], 0.02)[0]: out += os.read(fd, 65536)
    return out
select.select([fd], [], [], 5); drain(0.5)
for k in (b" ", b"e"):   # the oil buffer on big/
    os.write(fd, k); drain(1.5 + n / 4000)
os.write(fd, b":e src/a.c\r"); out = drain(1.0)
def lat():
    v = []
    for i in range(15):
        t = time.time(); os.write(fd, b"j")
        select.select([fd], [], [], 30); v.append((time.time() - t) * 1e3); drain(0.15)
    return v
quiet = lat()
stop = False
def build():
    i = 0
    while not stop:
        open("src/obj%d.o" % (i % 50), "w").close(); i += 1; time.sleep(0.02)
th = threading.Thread(target=build); th.start(); time.sleep(0.3); drain(0.2)
busy = lat(); stop = True; th.join()
os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
f = lambda v: "median %.1f ms (%.1f to %.1f)" % (statistics.median(v), min(v), max(v))
print("N=%d quiet: %s; with writes next to the open file: %s" % (n, f(quiet), f(busy)))
