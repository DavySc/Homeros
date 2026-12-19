'''Drives the editor in a terminal of 24 x 100 on a small C file and prints the end of what it drew.
  ASAN_OPTIONS=detect_leaks=0 python3 drive.py build/san/homeros ':Debug /bin/echo HELLO\\r'  '''
import os, pty, sys, time, select, re, tempfile
d = tempfile.mkdtemp(prefix='drive267-')
open(d + '/a.c', 'w').write('int main(void) { return 0; }\n')
exe, keys = sys.argv[1], sys.argv[2:]
pid, fd = pty.fork()
if pid == 0:
    os.environ['TERM'] = 'xterm-256color'
    os.chdir(d)
    os.execv(exe, [exe, 'a.c'])
import fcntl, termios, struct
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 100, 0, 0))
buf = b''
def pump(t):
    global buf
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: buf += os.read(fd, 65536)
            except OSError: return
pump(1.5)
for k in keys:
    os.write(fd, k.encode().decode('unicode_escape').encode()); pump(1.5)
txt = re.sub(rb'\x1b\[[0-9;?]*[a-zA-Z]|\x1b[()][A-Z0-9]|\x1b[=>]', b'\n', buf[-6000:]).decode('utf-8', 'replace')
print('\n'.join(l for l in txt.split('\n') if l.strip())[-1500:])
try: os.kill(pid, 9)
except OSError: pass
