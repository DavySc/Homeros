# ggyG on a 10 MB file: time from the keys to the end of the OSC 52, and that all of it arrives
import os, sys, tempfile, re, base64, time, pty, select, struct, fcntl, termios, signal
H = sys.argv[1]
d = tempfile.mkdtemp()
body = (b'0123456789abcdef' * 4 + b'\n') * (10 * 1024 * 1024 // 65)
open(d + '/big', 'wb').write(body)
env = dict(os.environ, HOME=d, XDG_STATE_HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d, TERM='xterm-256color')
for run in range(int(sys.argv[2])):
    pid, fd = pty.fork()
    if pid == 0: os.chdir(d); os.execve(H, [H, '-t', 'big'], env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
    out = b''
    while b'\x07' not in out: out += os.read(fd, 65536)
    time.sleep(0.5)
    while select.select([fd], [], [], 0.3)[0]: out += os.read(fd, 65536)
    t0 = time.time(); os.write(fd, b'ggyG'); out = b''
    parts = []; tail = b''
    while b'\x1b\\' not in tail and time.time() - t0 < 120:
        if select.select([fd], [], [], 1)[0]: c = os.read(fd, 1 << 20); parts.append(c); tail = tail[-1:] + c
    out = b''.join(parts)
    t1 = time.time()
    m = re.search(rb'\x1b\]52;c;([^\x1b]*)\x1b\\', out)
    ok = m and base64.b64decode(m.group(1)) == body
    rss = [l for l in open('/proc/%d/status' % pid) if l.startswith('VmHWM')][0].split()[1]
    print('run %d: %.2f s, %d bytes of base64, whole and equal: %s, peak memory %s kB' % (run, t1 - t0, len(m.group(1)) if m else 0, ok, rss))
    os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0); os.close(fd)
