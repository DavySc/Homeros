import os, pty, sys, time, select, signal, re
def run(args, keys, kill=False, cols=80, rows=24, env=None):
    pid, fd = pty.fork()
    if pid == 0:
        os.environ.update(env or {}); os.environ['TERM']='xterm-256color'
        os.execv(args[0], args)
    import fcntl, termios, struct
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
    os.kill(pid, signal.SIGWINCH)
    out = b''
    def rd(t):
        nonlocal out
        end = time.time() + t
        while time.time() < end:
            r,_,_ = select.select([fd],[],[],0.05)
            if r:
                try: out += os.read(fd, 65536)
                except OSError: return
    rd(1.5)
    for k in keys:
        os.write(fd, k.encode()); rd(0.4)
    rd(1.0)
    if kill: os.kill(pid, signal.SIGKILL)
    else: os.kill(pid, signal.SIGHUP)
    os.waitpid(pid, 0)
    return out
def screen(out, cols=80, rows=24):
    # a crude terminal: cursor moves and text
    import pyte
    s = pyte.Screen(cols, rows); st = pyte.ByteStream(s); st.feed(out)
    return '\n'.join(l.rstrip() for l in s.display)
