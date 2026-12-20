#!/usr/bin/env python3
"""drive.py COLSxROWS FILE STEP...: the editor in a pty; a step is keys (\\e Esc, \\r Enter, <F8>), 'wait:SEC', or 'dump:LABEL' (prints the screen)."""
import os, pty, sys, time, select, fcntl, termios, struct, pyte
cols, rows = map(int, sys.argv[1].split('x'))
home = os.environ['RVHOME']
env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=home, XDG_STATE_HOME=home, XDG_DATA_HOME=home, TERM='xterm-256color')
pid, fd = pty.fork()
if pid == 0:
    os.chdir(home)
    os.execve('/home/claude/Homeros/build/san/homeros', ['homeros', '-t'] + ([sys.argv[2]] if sys.argv[2] != '-' else []), env)
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
scr = pyte.Screen(cols, rows); st = pyte.ByteStream(scr)
def pump(sec):
    end = time.time() + sec
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: st.feed(os.read(fd, 65536))
            except OSError: return False
    return True
pump(1.5)
for s in sys.argv[3:]:
    if s.startswith('wait:'): pump(float(s[5:]))
    elif s.startswith('dump:'):
        print('----', s[5:]); print('\n'.join(l.rstrip() for l in scr.display)); print('cursor row %d col %d' % (scr.cursor.y, scr.cursor.x))
    else:
        b = s.replace('\\e', '\x1b').replace('\\r', '\r').replace('<F8>', '\x1b[19~').replace('<F5>', '\x1b[15~').replace('<C-w>', '\x17').replace('<C-c>', '\x03').replace('<C-.>', '\x1b[46;5u')
        os.write(fd, b.encode()); pump(0.6)
os.write(fd, b'\x1b\x1b:qa!\r'); pump(1.5)
try:
    p, stt = os.waitpid(pid, os.WNOHANG)
    print('exit', p, stt)
except Exception as x: print(x)
