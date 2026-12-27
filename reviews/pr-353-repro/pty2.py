# pty_nvim.py: keys typed into a real Neovim in a terminal (no feedkeys), the file it writes
import os, pty, sys, time, select, tempfile
def run(text, keys):
    d = tempfile.mkdtemp(); f = d + '/t.txt'; open(f, 'w').write(text)
    pid, fd = pty.fork()
    if pid == 0:
        os.environ['TERM'] = 'xterm'
        os.execvp('nvim', ['nvim', '--clean', '-n', '--cmd', 'set noswapfile', f])
    def drain(t):
        end = time.time() + t
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try: os.read(fd, 65536)
                except OSError: return
    drain(1.0)
    for k in keys: os.write(fd, k); drain(0.08)
    os.write(fd, b'\x1b:wq\r'); drain(0.8)
    try: os.waitpid(pid, os.WNOHANG)
    except OSError: pass
    return open(f, 'rb').read()
import sys
for ks in [b'r \x16 6 x u', b'r \x16 6 x u u', b'r \x16 6 5 x u', b'r \x16 0 6 5 x u', b'i \x16 6 x \x1b u', b'r \x16 6 l x u', b'r \x16 6 r l u \x12', b'v l r \x16 6 x u', b'r \x16 6 . u']:
    print(ks, '=>', run('abc def\n', ks.split(b' ')))
