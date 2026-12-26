#!/usr/bin/env python3
"""editor.py HOMEROS PROGRAM SOURCE LINE: the editor in a terminal of its own (30 x 100) on SOURCE, a breakpoint on
LINE, :Debug PROGRAM, 10 s at the stop, then F5 and :q! twice. Prints how the editor ended and any sanitizer report."""
import fcntl, os, pty, re, select, shutil, struct, sys, tempfile, termios, time
homeros, prog, src, line = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3]), int(sys.argv[4])
d = tempfile.mkdtemp()
shutil.copy(prog, d + "/prog"), shutil.copy(src, d + "/" + os.path.basename(src))
env = dict(os.environ, HOME=d, XDG_CONFIG_HOME=d + "/c", XDG_DATA_HOME=d + "/d", XDG_STATE_HOME=d + "/s", XDG_CACHE_HOME=d + "/k", TERM="xterm-256color")
pid, fd = pty.fork()
if pid == 0:
    os.chdir(d)
    os.execve(homeros, [homeros, "-t", os.path.basename(src)], env)
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 30, 100, 0, 0))
out = b""
def read(seconds):
    global out
    end = time.time() + seconds
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: return
read(3)   # its first output, before any key (raw mode flushes input)
for keys, wait in ((b"%dG\x1b[20~" % line, 1), (b":Debug ./prog\r", 10), (b"\x1b[15~", 3), (b":q!\r", 1), (b":q!\r", 3)):
    try: os.write(fd, keys)
    except OSError: break
    read(wait)
_, status = os.waitpid(pid, os.WNOHANG)
if not _:
    os.kill(pid, 9); print("editor.py: the editor was still running at the end")
else:
    print("editor.py: the editor ended with", "signal %d" % os.WTERMSIG(status) if os.WIFSIGNALED(status) else "exit code %d" % os.WEXITSTATUS(status))
text = out.decode("utf-8", "replace")
for m in re.findall(r"(ERROR: AddressSanitizer[^\r\n]*|SUMMARY[^\r\n]*|#[0-9]+ 0x[0-9a-f]+ in [^\r\n]*|runtime error[^\r\n]*)", text)[:14]: print("  " + m)
print("  Locals shown:", "Locals" in text)
shutil.rmtree(d, ignore_errors=True)
