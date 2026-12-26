#!/usr/bin/env python3
"""tui.py CONFORM < cases.jsonl: each case in Neovim's own terminal UI on a
80 x 24 pty, the mouse keys sent as the SGR sequences a terminal sends
(press, drag, release, wheel with their cell), so no <Cmd> sets the pointer.
Prints lines, cursor and each window's view, next to conform.py's answer."""
import sys, json, os, pty, time, select, tempfile, fcntl, termios, struct, re
def load(p):
    src = open(p).read(); g = {'__name__': 'c'}
    exec(compile(src.rstrip()[:-len('main()')], p, 'exec'), g); return g
C = load(sys.argv[1])
SP = {'<Esc>': '\x1b', '<CR>': '\r', '<BS>': '\x7f', '<Tab>': '\t', '<Up>': '\x1b[A', '<Down>': '\x1b[B', '<Right>': '\x1b[C', '<Left>': '\x1b[D', '<Del>': '\x1b[3~'}
BTN = {'LeftMouse': (0, 'M'), 'LeftDrag': (32, 'M'), 'LeftRelease': (0, 'm'), 'ScrollWheelUp': (64, 'M'), 'ScrollWheelDown': (65, 'M'), 'ScrollWheelLeft': (66, 'M'), 'ScrollWheelRight': (67, 'M')}
def enc(t):
    m = C['MOUSE_KEY'].match(t)
    if m: b, e = BTN[m[1]]; return '\x1b[<%d;%d;%d%s' % (b, int(m[3]) + 1, int(m[2]) + 1, e)
    if t in SP: return SP[t]
    m = re.match(r'<C-(.)>$', t)
    return chr(ord(m[1]) & 31) if m else t
def run(c):
    d = tempfile.mkdtemp(); f = d + '/f' + c.get('ext', '.txt'); o = d + '/out'
    open(f, 'w').write(c['text'])
    pid, fd = pty.fork()
    if pid == 0:
        os.environ['TERM'] = 'xterm-256color'
        os.execvp('nvim', ['nvim', '--clean', '--cmd', 'let g:loaded_matchit=1', '-c', C['SETUP'] + ' mouse=a mousetime=150 notimeout nottimeout number relativenumber', f])
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH', 24, 80, 0, 0))
    def drain(t):
        end = time.time() + t
        while time.time() < end:
            if select.select([fd], [], [], .02)[0]:
                try: os.read(fd, 65536)
                except OSError: return
    drain(1.0)
    last = None
    for k in c['keys']:
        for t in re.findall('<[^<>]+>|.', k):
            # a press on another cell, or a later one on the same, is told apart by 'mousetime'
            if t.startswith('<LeftMouse'): drain(.25 if c.get('slow') else .03)
            os.write(fd, enc(t).encode()); drain(.12 if t == '<Esc>' else .04)
    drain(.2)
    q = ("\x1b\x1b:call writefile([json_encode({'lines': getline(1, '$'), 'cursor': [line('.'), col('.') - 1], "
         "'view': map(range(1, winnr('$')), {_, w -> [getwininfo(win_getid(w))[0].topline, getwininfo(win_getid(w))[0].leftcol, line('.', win_getid(w)), col('.', win_getid(w)) - 1]})})], '%s')\r:qa!\r" % o)
    os.write(fd, q.encode()); drain(.8)
    try: os.kill(pid, 9)
    except OSError: pass
    os.waitpid(pid, 0); os.close(fd)
    return json.load(open(o)) if os.path.exists(o) else {'none': 1}
for ln in sys.stdin:
    if not ln.strip() or ln[0] == '#': continue
    c = json.loads(ln); c = c.get('case', c)
    t = run(c)
    w = C['nvim1']([dict(c, feed=C['mouse_feed'](c['keys']))])[0]
    eq = lambda a, b: a.get('lines') == b.get('lines') and a.get('cursor') == b.get('cursor') and (b.get('view') is None or a.get('view') == b.get('view'))
    r = [json.dumps(c['keys'], ensure_ascii=False), 'conform.py %s the terminal' % ('=' if eq(t, w) else '!=')]
    for d in [a for a in sys.argv[2:] if a != '-v']:
        g = C['ours'](d, c); r.append('%s %s the terminal' % (d.split('/')[-4] if d.count('/') > 3 else 'pr', '=' if eq(t, dict(g, view=g.get('view') if w.get('view') else None)) and (not w.get('view') or g.get('view') == t.get('view')) else '!='))
    print(' | '.join(r)); 
    if '-v' in sys.argv or 'none' in t: print('   tui ', [l[:30] for l in t.get('lines', [])][:4], t.get('cursor'), t.get('view')); print('   harn', [l[:30] for l in w.get('lines', [])][:4], w.get('cursor'), w.get('view'))
