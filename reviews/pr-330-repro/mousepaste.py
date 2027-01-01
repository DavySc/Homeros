#!/usr/bin/env python3
"""mousepaste.py BINARY: through a pty, mouse reports and a bracketed paste in one stream: a paste holding the bytes of a mouse
report stays text; a click before and a wheel after it are taken as mouse keys; a paste split inside a report's bytes too."""
import os, sys, time, select, pty, tempfile, fcntl, termios, struct
CASES = [
 ('a mouse report inside a paste is text', b"i\x1b[200~A\x1b[<0;5;5MB\x1b[<64;1;1M\x1b[201~Z\x1b:wq\r", "A\x1b[<0;5;5MB\x1b[<64;1;1MZone two\nline 2\nline 3\n", 1),
 ('a click on line 2, then a paste in Normal mode', b"\x1b[<0;1;2M\x1b[<0;1;2m\x1b[200~XY\x1b[201~:wq\r", "one two\nlXYine 2\nline 3\n", 1),
 ('a paste, then a click on line 3 and x', b"\x1b[200~XY\x1b[201~\x1b[<0;1;3M\x1b[<0;1;3mx:wq\r", "oXYne two\nline 2\nine 3\n", 1),
 ('wheel reports around a paste', b"\x1b[<65;1;1M\x1b[200~P\x1b[201~\x1b[<64;1;1M:wq\r", "one two\nline 2\nlPine 3\n", 1),
 ('one byte a write', b"i\x1b[200~A\x1b[<0;5;5MB\x1b[201~\x1b\x1b[<0;1;3M\x1b[<0;1;3mx:wq\r", "A\x1b[<0;5;5MBone two\nline 2\nine 3\n", 0),
]
def run(binary, data, chunk):
    d = tempfile.mkdtemp(); path = os.path.join(d, "f"); open(path, "w").write("one two\nline 2\nline 3\n")
    env = dict(os.environ, TERM='xterm-256color', XDG_STATE_HOME=d + '/state', XDG_DATA_HOME=d + '/data')
    pid, fd = pty.fork()
    if pid == 0: os.execvpe(binary, [binary, '-t', path], env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
    select.select([fd], [], [], 5); time.sleep(0.5)
    out = b''; i = 0; t0 = time.time(); done = False
    while not done and time.time() - t0 < 20:
        r, w, _ = select.select([fd], [fd] if i < len(data) else [], [], 0.05)
        if r:
            try:
                b = os.read(fd, 65536); out += b
                if not b: done = True
            except OSError: done = True
        if w and i < len(data):
            n = len(data) - i if chunk else 1
            i += os.write(fd, data[i:i + n])
            if not chunk: time.sleep(0.01)
        if not r and not w and os.waitpid(pid, os.WNOHANG)[0]: done = True
    try: os.kill(pid, 9)
    except OSError: pass
    return open(path).read(), out
bad = 0
for name, data, want, chunk in CASES:
    got, out = run(sys.argv[1], data, chunk)
    ok = got == want; bad += not ok
    print('ok  ' if ok else 'FAIL', name, '' if ok else '\n   want %r\n   got  %r' % (want, got))
print(len(CASES), 'cases:', bad, 'fail')
