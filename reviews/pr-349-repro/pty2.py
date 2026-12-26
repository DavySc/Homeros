#!/usr/bin/env python3
"""pty2.py HOMEROS < cases.jsonl: each case typed into Neovim's terminal UI and
into `homeros -t` on a 80 x 24 pty (mouse keys as SGR sequences, ex commands
as typed), then :w; compares the file each wrote.  For cases conform.py
cannot hold: two buffers in two windows."""
import sys, json, os, pty, time, select, tempfile, fcntl, termios, struct, re, signal
SP = {'<Esc>': '\x1b', '<CR>': '\r', '<BS>': '\x7f', '<Tab>': '\t'}
BTN = {'LeftMouse': (0, 'M'), 'LeftDrag': (32, 'M'), 'LeftRelease': (0, 'm'), 'ScrollWheelUp': (64, 'M'), 'ScrollWheelDown': (65, 'M'), 'ScrollWheelLeft': (66, 'M'), 'ScrollWheelRight': (67, 'M')}
MK = re.compile(r'<(\w+):(\d+),(\d+)>$')
def enc(t):
    m = MK.match(t)
    if m: b, e = BTN[m[1]]; return '\x1b[<%d;%d;%d%s' % (b, int(m[3]) + 1, int(m[2]) + 1, e)
    if t in SP: return SP[t]
    m = re.match(r'<C-(.)>$', t)
    return chr(ord(m[1]) & 31) if m else t
SET = 'set noswapfile nomore expandtab shiftwidth=4 softtabstop=4 autoindent smarttab nostartofline backspace=indent,eol,start tabstop=8 virtualedit=block nowrap shortmess+=I splitbelow splitright scrolloff=6 mouse=a notimeout nottimeout number relativenumber'
def run(argv, c, env=None):
    d = tempfile.mkdtemp(); f = d + '/f.txt'
    open(f, 'w').write(c['text'])
    open(d + '/long.txt', 'w').write(''.join('long %d %s\n' % (i, 'a' * 100) for i in range(80)))
    pid, fd = pty.fork()
    if pid == 0:
        os.environ['TERM'] = 'xterm-256color'; os.environ['HOME'] = d; os.environ['XDG_STATE_HOME'] = d; os.environ['XDG_CONFIG_HOME'] = d
        os.environ['ASAN_OPTIONS'] = 'log_path=%s/asan' % d; os.environ['UBSAN_OPTIONS'] = 'log_path=%s/ubsan:print_stacktrace=1' % d
        os.chdir(d); os.execvp(argv[0], argv + [f])
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
    scr = b''
    def drain(t):
        nonlocal scr
        end = time.time() + t
        while time.time() < end:
            if select.select([fd], [], [], .02)[0]:
                try: scr += os.read(fd, 65536)
                except OSError: return
    drain(1.2)
    for k in c['keys']:
        for t in ([k] if MK.match(k) or k in SP or re.match(r'<C-.>$', k) else list(k)):
            try: os.write(fd, enc(t).encode())
            except OSError: break
            drain(.15 if t in ('<Esc>', '<CR>') else .05)
    drain(.3)
    try: os.write(fd, b'\x1b\x1b:w\r'); drain(.5); os.write(fd, b':qa!\r'); drain(.5)
    except OSError: pass
    try: os.kill(pid, 9)
    except OSError: pass
    _, st = os.waitpid(pid, 0); os.close(fd)
    logs = ''.join(open(d + '/' + x, errors='replace').read() for x in os.listdir(d) if x.startswith(('asan', 'ubsan')))
    return open(f, errors='replace').read(), logs, scr
homs = [x for x in sys.argv[1:] if x[0] != '-']; nd = [0] * len(homs); n = 0
for i, ln in enumerate(sys.stdin):
    if not ln.strip() or ln[0] == '#': continue
    c = json.loads(ln); n += 1
    a, _, _ = run(['nvim', '--clean', '-c', SET], c)
    R = [run([h, '-t'], c) for h in homs]
    for j, (b, logs, scr) in enumerate(R): nd[j] += bool(a != b or logs)
    if any(a != b or logs for b, logs, _ in R) or '-v' in sys.argv:
        print('%d %s %s' % (i, ' '.join('SANITIZER' if logs else 'DIFF' if a != b else 'same' for b, logs, _ in R), json.dumps(c['keys'])))
        print('   nvim', repr(a)[:200])
        for b, logs, _ in R:
            print('   ours', repr(b)[:200])
            if logs: print(logs[:1500])
    sys.stdout.flush()
print('%d cases; differ from Neovim or trip a sanitizer: %s' % (n, nd))
