import os, pty, sys, time, select, re, struct, fcntl, termios
exe, f, mode = sys.argv[1], sys.argv[2], sys.argv[3]
pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm-256color"
    os.execv(exe, [exe, "-t", f])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
out = b""
def rd(t):
    global out
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: return
rd(3)
def send(b, t=1.0):
    os.write(fd, b); rd(t)
if mode == "K":
    send(b"/add1(2\r"); mark = len(out); send(b"K", 3)
else:
    send(b"7Go", 1); mark = len(out); send(b"pri", 2); send(b"\x00", 3)
txt = re.sub(rb"\x1b\[[0-9;?]*[a-zA-Z]", b" ", out[mark:]).decode("utf8", "replace")
print(repr(re.sub(r"\s+", " ", txt))[:700])
send(b"\x1b\x1b:q!\r", 0.5)
