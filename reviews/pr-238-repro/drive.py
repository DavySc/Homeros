"""drive.py BINARY FILE KEYS...: the editor in a pty; after each KEYS chunk prints the
bytes it drew (escape codes shown), and at the end how the process ended"""
import os, sys, time, signal, fcntl, termios, struct
sys.path.insert(0, '/home/claude/Homeros/tests')
import ptyrun
binary, cwd, file = sys.argv[1], sys.argv[2], sys.argv[3]
os.chdir(cwd)
os.environ['TERM'] = 'xterm-256color'; os.environ['HOME'] = cwd
os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'
pid, fd = ptyrun.spawn([binary, file])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0)); os.kill(pid, signal.SIGWINCH)
out = ptyrun.drain(fd, 1.5)
for k in sys.argv[4:]:
    os.write(fd, k.encode().decode('unicode_escape').encode('latin1'))
    o = ptyrun.drain(fd, 1.5)
    print('--- after %r: %d bytes' % (k, len(o)))
    print(o.decode('utf-8', 'replace').replace('\x1b', '␛')[-1800:])
os.write(fd, b'\x1b'); ptyrun.drain(fd, 0.5); os.write(fd, b':q!\r')
ptyrun.drain(fd, 1)
try:
    p, st = os.waitpid(pid, os.WNOHANG)
    if p == 0: os.kill(pid, 9); p, st = os.waitpid(pid, 0); print('END: still running, killed')
    elif os.WIFSIGNALED(st): print('END: killed by signal', os.WTERMSIG(st))
    else: print('END: exit status', os.WEXITSTATUS(st))
except ChildProcessError: print('END: gone')
