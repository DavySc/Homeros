import os, pty, sys, time, select, pyte, fcntl, termios, struct
ROWS, COLS = 30, 130
keys = sys.argv[2:]
pid, fd = pty.fork()
if pid == 0:
    os.environ.update(TERM='xterm-256color', COLORTERM='truecolor', XDG_STATE_HOME='/tmp/rv/tty/state', HOME='/tmp/rv/tty/home')
    os.execv(sys.argv[1], [sys.argv[1], '-t', 'a.c'])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', ROWS, COLS, 0, 0))
scr = pyte.Screen(COLS, ROWS); st = pyte.ByteStream(scr)
def pump(t):
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: st.feed(os.read(fd, 65536))
            except OSError: return
pump(1.5)
for k in keys:
    os.write(fd, k.encode().decode('unicode_escape').encode('latin1')); pump(0.8)
pump(1.0)
for y in range(ROWS):
    print(''.join(scr.buffer[y][x].data for x in range(COLS)).rstrip())
print('--- colours (fg/bg) per row at a few columns')
for y in range(ROWS):
    row = scr.buffer[y]
    segs = []; last = None
    for x in range(COLS):
        k = (row[x].fg, row[x].bg, row[x].reverse)
        if k != last: segs.append(f'{x}:{row[x].fg}/{row[x].bg}{"R" if row[x].reverse else ""}'); last = k
    print(y, ' '.join(segs)[:230])
os.kill(pid, 9)
