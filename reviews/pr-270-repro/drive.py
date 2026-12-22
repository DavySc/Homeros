# python3 drive.py HOMEROS STEPS...: the editor in a pty on main.c; each step is keys (\e for Esc); prints the screen after each
import os, pty, select, sys, time, pyte
exe, steps = sys.argv[1], sys.argv[2:]
screen = pyte.Screen(100, 30); stream = pyte.ByteStream(screen)
pid, fd = pty.fork()
if pid == 0:
    os.environ.update(TERM='xterm-256color', HOME=os.getcwd(), XDG_CONFIG_HOME=os.getcwd(), XDG_STATE_HOME=os.getcwd(), XDG_DATA_HOME=os.getcwd(), XDG_CACHE_HOME=os.getcwd(), ASAN_OPTIONS='detect_leaks=0:log_path=asan.log')
    os.execv(exe, [exe, '-t', 'main.c'])
import fcntl, struct, termios
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 30, 100, 0, 0))
def pump(t):
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: stream.feed(os.read(fd, 65536))
            except OSError: return False
    return True
def show(title):
    print('== ' + title)
    for l in screen.display:
        if l.strip() and l.strip() != '~': print('  ' + l.rstrip())
pump(2.0)
for s in steps:
    os.write(fd, s.encode().decode('unicode_escape').encode('latin1'))
    alive = pump(2.5); show(repr(s))
    if not alive: break
try: os.kill(pid, 15)
except OSError: pass
