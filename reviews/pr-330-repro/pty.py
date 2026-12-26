#!/usr/bin/env python3
"""drv.py BINARY FILE STEP...: runs BINARY -t FILE in a pty; each STEP is python-escaped bytes to write, or 'sleep:S';
prints all output bytes (repr) to stdout at the end, raw to /tmp/out.bin"""
import os, sys, time, select, pty, codecs, signal
binary, path, steps = sys.argv[1], sys.argv[2], sys.argv[3:]
pid, fd = pty.fork()
if pid == 0:
    os.environ['TERM'] = 'xterm-256color'
    os.execv(binary, [binary, '-t', path])
import fcntl, termios, struct
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
out = b''
def pump(t):
    global out
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: return
pump(1.0)
marks = []
for s in steps:
    if s.startswith('sleep:'): pump(float(s[6:])); continue
    if s == 'mark': marks.append(len(out)); continue
    data = codecs.escape_decode(s.encode())[0]
    i = 0
    while i < len(data):
        r, w, _ = select.select([fd], [fd], [], 1)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: break
        if w: i += os.write(fd, data[i:i + 256])
    pump(0.3)
pump(0.5)
open('/tmp/out.bin', 'wb').write(out)
open('/tmp/out.marks', 'w').write(' '.join(map(str, marks)))
try: os.kill(pid, signal.SIGKILL)
except OSError: pass
