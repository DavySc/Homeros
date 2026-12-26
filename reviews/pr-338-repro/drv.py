import os, pty, select, time, shutil, fcntl, termios, struct, signal, subprocess, pyte
BIN = "/home/claude/Homeros/build/san/homeros"
def fresh(name):
    d = "/tmp/rv/run/" + name
    shutil.rmtree(d, ignore_errors=True); os.makedirs(d + "/home"); os.makedirs(d + "/w")
    for k, v in (("HOME", "/home"), ("XDG_STATE_HOME", "/state"), ("XDG_DATA_HOME", "/data"), ("XDG_CONFIG_HOME", "/config"), ("XDG_CACHE_HOME", "/cache")): os.environ[k] = d + v
    os.environ["TERM"] = "xterm-256color"; os.environ.pop("WAYLAND_DISPLAY", None)
    os.environ["ASAN_OPTIONS"] = "detect_leaks=0:log_path=" + d + "/asan"
    return d + "/w"
class Ed:
    def __init__(self, args, cwd):
        self.scr = pyte.Screen(100, 30); self.st = pyte.ByteStream(self.scr)
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.chdir(cwd); os.execvp(BIN, [BIN, "-t"] + args)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
        select.select([self.fd], [], [], 10); self.read(0.8)
    def read(self, t):
        end = time.time() + t
        while time.time() < end:
            if select.select([self.fd], [], [], 0.02)[0]:
                try: self.st.feed(os.read(self.fd, 65536))
                except OSError: break
    def keys(self, k, t=0.4):
        os.write(self.fd, k.encode() if isinstance(k, str) else k); self.read(t)
    def text(self): return "\n".join(l.rstrip() for l in self.scr.display)
    def has(self, s): return s in self.text()
    def until(self, s, t=20):
        a = time.time()
        while time.time() - a < t:
            if self.has(s): return time.time() - a
            self.read(0.05)
        return None
    def kill(self):
        try: os.kill(self.pid, signal.SIGKILL); os.waitpid(self.pid, 0)
        except Exception: pass
def sh(c, cwd): return subprocess.run(c, shell=True, cwd=cwd, capture_output=True, text=True)
