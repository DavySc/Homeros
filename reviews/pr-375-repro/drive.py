# Runs an editor in a pseudo-terminal, sends keys, returns all it wrote.
# usage as module: run(argv, keys, env, cwd) -> bytes
import os, pty, select, time, sys, re, signal, struct, fcntl, termios
def run(argv, keys, env=None, cwd=None, settle=0.4, total=15):
    pid, fd = pty.fork()
    if pid == 0:
        if cwd: os.chdir(cwd)
        os.execvpe(argv[0], argv, env or os.environ)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
    out = b''
    def pump(t):
        nonlocal out
        end = time.time() + t; got = False; cap = time.time() + 3 * t + 1
        while True:
            r, _, _ = select.select([fd], [], [], max(0, min(0.05, end - time.time())))
            if r:
                try: d = os.read(fd, 65536)
                except OSError: return False
                if not d: return False
                out += d; got = True; end = min(time.time() + t, cap)
            elif time.time() >= end: return True
    # wait for first output
    t0 = time.time()
    while not out and time.time() - t0 < total: pump(0.1)
    pump(settle)
    for k in keys:
        if isinstance(k, float): pump(k); continue
        os.write(fd, k); pump(settle)
    try: os.kill(pid, signal.SIGKILL)
    except OSError: pass
    try: os.waitpid(pid, 0)
    except OSError: pass
    os.close(fd)
    return out
def oscs(out):
    return re.findall(rb'\x1b\](.*?)(?:\x07|\x1b\\)', out, re.S)
