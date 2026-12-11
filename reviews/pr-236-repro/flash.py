# flash.py HOMEROS: SPC l on PostgreSQL in the real editor in a terminal; does "TRAN" reach the terminal?
import os, pty, sys, time, select, tempfile, subprocess
d = tempfile.mkdtemp(prefix='flash')
os.makedirs(d + '/cfg/homeros')
open(d + '/cfg/homeros/sql', 'w').write('pg pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s pg\n' % (os.environ['SQL_PG_PASSWORD'], d))
os.chmod(d + '/cfg/homeros/sql', 0o600)
open(d + '/q.sql', 'w').write('select 1 as one\n')
env = dict(os.environ, HOME=d, XDG_CONFIG_HOME=d + '/cfg', XDG_STATE_HOME=d + '/st', XDG_CACHE_HOME=d + '/ca', TERM='xterm-256color')
pid, fd = pty.fork()
if pid == 0:
    os.chdir(d)
    os.execve(sys.argv[1], [sys.argv[1], '-t', 'q.sql'], env)
import fcntl, termios, struct
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 30, 100, 0, 0))
def read(sec):
    out = b''; end = time.time() + sec
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.05)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: break
    return out
read(2.0)
os.write(fd, b'\x1b[15~'); out = read(3.0)   # F5: log in, plain run
print('plain F5: TRAN written to the terminal:', b'TRAN' in out, '| results:', b'Completion' in out)
for i in range(5):
    os.write(fd, b' l'); out = read(2.0)
    print('SPC l run %d: plan shown: %s, "TRAN" written to the terminal %d time(s)' % (i, b'Total cost' in out or b'Result' in out, out.count(b'TRAN')))
os.write(fd, b':q!\r:q!\r'); read(1.0)
