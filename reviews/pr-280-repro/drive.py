import os, pty, sys, time, select
exe, keys, args = sys.argv[1], sys.argv[2].encode().decode('unicode_escape').encode('latin1'), sys.argv[3:]
pid, fd = pty.fork()
if pid == 0:
    os.environ['TERM'] = 'xterm-256color'
    os.execv(exe, [exe, '-t'] + args)
import fcntl, termios, struct
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 30, 100, 0, 0))
out = b''
def rd(t):
    global out
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: return
rd(1.5)
for k in keys.split(b'|'):
    os.write(fd, k); rd(0.5)
rd(0.5)
try: os.kill(pid, 9)
except OSError: pass
_, st = os.waitpid(pid, 0)
i = out.find(b'core: the line memo')
print('status', st, out[i:i+120] if i >= 0 else b'no memo abort')
