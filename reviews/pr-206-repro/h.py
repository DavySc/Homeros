"""harness: Homeros in a pty; steps are bytes (keys), callables (outside actions) or floats (wait)."""
import os, sys, time, signal, tempfile, select, pty, shutil
sys.path.insert(0, "/home/claude/Homeros/tests")
import pyte
BIN = os.environ.get("HBIN", "/home/claude/Homeros/build/san/homeros")
def run(setup, steps, args=(), rows=24, cols=80, wait=0.4, env=None):
    d = tempfile.mkdtemp(prefix="rv206-")
    os.chdir(d)
    os.environ["XDG_STATE_HOME"] = os.path.join(d, ".state"); os.environ["XDG_DATA_HOME"] = os.path.join(d, ".data")
    os.environ["ASAN_OPTIONS"] = "detect_leaks=0"
    if env: os.environ.update(env)
    setup(d)
    pid, fd = pty.fork()
    if pid == 0:
        os.execv(BIN, [BIN, "-t"] + list(args))
    import fcntl, termios, struct
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
    scr = pyte.Screen(cols, rows); st = pyte.ByteStream(scr)
    raw = b""
    def drain(t):
        nonlocal raw
        end = time.time() + t
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try: b = os.read(fd, 65536)
                except OSError: return
                raw += b; st.feed(b)
    select.select([fd], [], [], 5); drain(0.5)
    shots = []
    for s in steps:
        if isinstance(s, (int, float)): drain(s)
        elif callable(s): s(d)
        elif s == "shot": shots.append("\n".join(l.rstrip() for l in scr.display))
        else:
            try: os.write(fd, s)
            except OSError: pass
            drain(wait)
    drain(0.3)
    p, status = os.waitpid(pid, os.WNOHANG)
    dead = p != 0
    if not dead:
        os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
    san = b"AddressSanitizer" in raw or b"runtime error" in raw
    return dict(dir=d, shots=shots, final="\n".join(l.rstrip() for l in scr.display), dead=dead, san=san, raw=raw)
