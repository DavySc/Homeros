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
for text, keys in [('abc def\n', [b'r', b'\x16', b'3', b'3', b'l', b'x']), ('abc def\n', [b'2', b'r', b'\x16', b'6', b'5', b'.']),
                   ('abc def\n', [b'V', b'r', b'\x16', b'6', b'5', b'r', b'l', b'u']), ('abc def\n', [b'r', b'\x16', b'3', b'\x16', b'l', b'x']),
                   ('abc def\n', [b'r', b'\x16', b'1', b'2', b'7', b'l', b'x']), ('abc def\n', [b'r', b'\x16', b'3', b'l', b'x']), ('abc def\n', [b'r', b'\x16', b'\x03', b'l', b'x']),
                   ('abc def\n', [b'v', b'l', b'r', b'\x16', b'0', b'0', b'3']), ('abc def\n', [b'r', b'\x16', b'\x7f', b'l', b'x']), ('abc def\n', [b'r', b'\x7f', b'l', b'x'])]:
    print(text.encode(), b' '.join(keys), '=>', run(text, keys))
