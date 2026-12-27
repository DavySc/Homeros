import os, pty, sys, time, select, re, shutil, tempfile
mode, steps = sys.argv[1], sys.argv[2:]
d = tempfile.mkdtemp(prefix='drv', dir="/tmp")
os.makedirs(d + '/p'); open(d + '/p/P.csproj', 'w').write('<Project Sdk="Microsoft.NET.Sdk"></Project>\n')
open(d + '/p/A.cs', 'w').write('class A { string s; }\n'); open(d + '/p/B.cs', 'w').write('class B { }\n')
env = dict(os.environ, CSLS_MODE=mode, HOME=d, XDG_STATE_HOME=d + '/st', XDG_DATA_HOME=d + '/da', XDG_CONFIG_HOME=d + '/co', TERM='xterm-256color', ASAN_OPTIONS='detect_leaks=1')
pid, fd = pty.fork()
if pid == 0:
    os.chdir(d); os.execve('build/san/homeros', ['homeros', '-t', 'p/A.cs'], env)
import fcntl, termios, struct
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 30, 100, 0, 0))
out = b''
def rd(t):
    global out
    end = time.time() + t
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if r:
            try: out += os.read(fd, 65536)
            except OSError: return
rd(2)
for s in steps:
    if s.startswith('sleep'): rd(float(s[5:]))
    else: os.write(fd, s.replace('<CR>', '\r').encode()); rd(0.5)
rd(1)
t = out.decode('utf-8', 'replace')
t = re.sub(r'\x1b\[[0-9;?]*[a-zA-Z]', '', t)
for l in t.split('\n'):
    if "E492" in l or re.search(r'ERROR|Sanitizer|runtime error|#\d+ 0x|SUMMARY|freed by|allocated by|E\d+:|dotnet:|bad ', l): print(l[:230])
try: os.kill(pid, 9)
except Exception: pass
