# probe.py KIND SEED N : random cases of one kind against Neovim, on the PR's driver and the base's (main + PR 395)
import sys, re, os, random, json
sys.path.insert(0, '/tmp/l4/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
kind, seed, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
PR, BASE = '/tmp/l4/build/san/conform_drv', '/tmp/lb/build/san/conform_drv'
R = random.Random(seed)
ch = R.choice
W = ['ab', 'cd', 'x', 'foo', 'é', '日本', 'e\u0301', 'bar_1', '(a)', 'supercalifragilistic', 'do,', '7', '{', '}']
def longline(ind=None):
    ind = ch(['', '', '  ', '    ', '\t', ' \t', '\t  ']) if ind is None else ind
    return ind + ch([' ', ' ', '  ', '\t', ' \t ']).join(ch(W) for _ in range(R.randint(12, 60)))
def pos(): return ch(['', '%d|' % R.randint(1, 140), '$', 'w' * R.randint(1, 9), '%dw' % R.randint(1, 40), 'j', 'G', 'gg', 'e', '0', '^', 'f ', '%dl' % R.randint(1,90)])
def toks(s): return re.findall('<PasteStart>.*?<PasteEnd>|<[^<>]+>|.', s, re.S)
def gq():
    t = ''.join(ch([longline(), longline(), 'short line\n'[:-1], '', '  two words']) + '\n' for _ in range(R.randint(1, 4)))
    k = ''
    if R.random() < .5: k += '<C-w>' + ch('sv') + pos() + pos() + ch(['', '<C-w>w', '<C-w>w' + pos() + '<C-w>w', '<C-w>w'+pos()+'<C-w>s'+pos()+'<C-w>w'])
    for m in R.sample('abcd', R.randint(0, 3)): k += pos() + pos() + 'm' + m
    if R.random() < .3: k += pos() + 'ix<Esc>'          # `. ^ and the change list
    if R.random() < .3: k += pos() + 'v' + pos() + '<Esc>'   # < >
    k += pos() + pos()
    k += ch(['gqq', 'gqq', 'gqj', 'gqap', 'gqG', 'gqgg', 'Vgq', 'vjgq', 'v' + pos() + 'gq', '<C-v>' + pos() + 'gq', 'gqip', '2gqq', 'gq}', 'Jgqq', 'gqqgqq', 'VGgq', 'VGJgqq'])
    for _ in range(R.randint(1, 4)):
        k += ch(['`a', '`b', '`c', "'a", 'gv', 'gvd', '<C-w>w', '<C-w>wrX', '`[', '`]', '`.', 'g;', 'g;g;', 'g,', '`^', 'gi!<Esc>', 'u', '<C-r>', 'u`a', 'u<C-w>w', 'rX', '`>', '.', 'ix<Esc>', 'uu', 'u<C-r>`a', 'u<C-r>gv', 'u<C-r><C-w>w', 'gqq', 'J'])
    k += ch(['', 'rZ', 'iZ<Esc>'])
    return {'text': t, 'keys': toks(k)}
def enter():
    t = ''.join(ch(['', 'ab cd', '  ab cd ', '\tab', 'x', '    ', 'ab  cd  ', 'é 日本 e\u0301']) + '\n' for _ in range(R.randint(1, 5)))
    k = ''
    for _ in range(R.randint(1, 4)):
        k += pos() + pos() + ch(['i', 'a', 'A', 'I', 'o', 'O', 'cw', 'S', 'R', 'C', 's', '2i', 'gi', 'cc', 'ce', '<C-v>jI', '<C-v>j$A', 'vc', 'gI'])
        for _ in range(R.randint(1, 5)): k += ch(['<CR>', '<CR>', '<CR>', 'x', ' ', 'xy', '<BS>', '<C-w>', '<C-u>', '<Left>', '<Right>', '<Home>', '<End>', '<Up>', '<Down>', '<C-t>', '<C-d>', '<Tab>', '<C-o>0', '<C-o>$', '<C-j>', '  ', '<Del>', '<C-r>.', '<PageUp>', '<PageDown>'])
        k += '<Esc>'
        for _ in range(R.randint(0, 4)): k += ch(['g;', 'g;', 'g,', '`.', "'.", 'u', '<C-r>', '.', 'gi', 'gi<Esc>', 'x', 'dd', 'J', 'p', 'P', '2g;', '3g;', '2g,', '`^', '`[', '`]', 'gg', 'G', 'j', 'k', 'yy'])
    k += ch(['', 'rZ', 'g;rZ', 'g;g;rZ', 'g;g;g;rZ', 'g;g,rZ', '2g;rZ'])
    return {'text': t, 'keys': toks(k), **({'ext': ch(['.go', '.rkt'])} if R.random() < .3 else {})}
def block():   # CTRL-T/CTRL-D in a block insert, aW in a block on a Tab, = on a block, a block from a control character
    t = ''.join(ch(['', '\tab cd', 'ab\tcd', '\t', '\t\tx', 'ab cd ef', '日本 ab', 'x', '  if x {', 'default', 'b', '(a (b', '\x01ab', 'a\x16b', '}', 'é\tq', 'e\u0301 x']) + '\n' for _ in range(R.randint(1, 5)))
    k = pos()
    if R.random() < .25: k += ch(['i', 'cw', 'A']) + '<PasteStart>' + ch(['\x01', '\x16', '\n(\x01\x16', '\x1b x', 'a\x01']) + '<PasteEnd><Esc>' + pos()
    k += '<C-v>'
    for _ in range(R.randint(0, 4)): k += ch(['j', 'k', 'l', 'h', '$', 'w', 'e', 'b', 'gg', 'G', ' ', '3l', '9l', 'o', 'O', '0', '<BS>', 'aw', 'aW', 'iw', 'iW', 'ap', 'ip', 'a(', 'i{', '2aW', 'E', 'W', 'B', '<CR>', '-', '+', '%d|' % R.randint(1, 20)])
    x = R.random()
    if x < .3:
        k += ch(['I', 'A', '$A', 'c', 's', 'C'])
        for _ in range(R.randint(1, 4)): k += ch(['<C-t>', '<C-t>', '<C-d>', '<C-d>', 'x', ' ', '<Tab>', '0<C-d>', '^<C-d>', '<BS>', '<Left>', '<Right>', '<CR>'])
        k += '<Esc>'
    elif x < .55: k += '=' + ch(['', 'x', 'rZ', 'l', 'h', 'iZ<Esc>', 'aZ<Esc>', 'p', '.', 'j', '$', 'gv', 'D', '~', 'u', 'w', 'b', 'k', 'J', 'A!<Esc>'])
    elif x < .8: k += ch(['d', 'x', 'X', '<Del>', 'y', '~', 'U', 'u', 'rZ', 'J', '>', '<', 'p', 'P', '<PasteStart>q<PasteEnd>', 'o<Esc>', 'gq', 'c!<Esc>', 'D', 'Y'])
    else: k += ch(['<Esc>', 'v', 'V'])
    k += ch(['', '', 'rX', 'gvd', 'u', 'iZ<Esc>', 'p', '.'])
    c = {'text': t, 'keys': toks(k)}
    if R.random() < .4: c['ext'] = ch(['.go', '.rkt', '.go'])
    return c
ACC = ['\u0301', '\u0300', 'e\u0301', '\u0301x', 'a', 'é', '\u0301\u0300', ' \u0301', '\n\u0301', '\u0301\n', '日', 'ab\u0301', '\u200d', '']
def paste():
    t = ''.join(ch(['', 'ab cd', 'e\u0301 a\u0300b', 'a\u0301\u0300 b', '\u0301ab', 'é ü', 'ab\u0301', '\t\u0301x', '日本 x', 'x']) + '\n' for _ in range(R.randint(1, 4)))
    k = pos() + ch(['v', 'v', 'V', '<C-v>', 'gh', 'viw', 'vaw', 'v$', 'vj', '<C-v>j', '<C-v>$', 'v0', 'vb', 'vhh', 'vl', 'vll', 'vo', '<C-v>jl', 'gH'])
    for _ in range(R.randint(0, 2)): k += ch(['l', 'h', 'j', 'k', 'w', 'b', '$', '0', 'o', 'e'])
    k += '<PasteStart>' + ''.join(ch(ACC) for _ in range(R.randint(0, 3))) + '<PasteEnd>'
    for _ in range(R.randint(0, 3)): k += ch(['<Esc>', 'x', 'u', '.', 'p', 'P', 'gv', 'rZ', 'iZ<Esc>', '<PasteStart>\u0301<PasteEnd>', '<PasteStart>q<PasteEnd>', 'aZ<Esc>', '`[', '`]', 'gvd', 'l', 'h', '<C-r>', 'vp', 'vP', 'viwp', '"-p', 'Z'])
    return {'text': t, 'keys': toks(k)}
def m(kind=None):
    r, c = R.randrange(0, 8), R.randrange(0, 40)
    kind = R.randrange(6) if kind is None else kind
    if kind == 0: return '<LeftMouse:%d,%d>' % (r, c)
    if kind == 1: return '<LeftMouse:%d,%d><LeftRelease:%d,%d>' % (r, c, r, c)
    if kind == 2: return '<LeftMouse:%d,%d><LeftDrag:%d,%d><LeftRelease:%d,%d>' % (r, c, r + 1, c + 3, r + 1, c + 3)
    return ch(['<ScrollWheelDown:%d,%d>', '<ScrollWheelUp:%d,%d>', '<ScrollWheelLeft:%d,%d>', '<ScrollWheelRight:%d,%d>']) % (r, c)
def wheel():
    t = ''.join(ch(['', 'ab cd ef gh ij kl mn op qr st uv wx yz ab cd ef gh ij', 'second line here', 'third', '\tfoo bar', ' '.join(ch(W) for _ in range(40))]) + '\n' for _ in range(R.randint(3, 50)))
    first = ch(['', '', '<C-w>s', '<C-w>v'])
    k = ''
    for _ in range(R.randint(2, 7)):
        x = R.random()
        if x < .3: k += ch(['d', 'y', 'c', '<', '>', 'gU', 'g~', 'd', 'gq', '!', '=', 'v', 'V']) + (m(0) if R.random() < .7 else m()) ; k += '<Esc>' if k.endswith('>') and R.random() < .2 else ''
        elif x < .5: k += m(3)
        elif x < .6:
            w = m(3); k += w
            rc = re.search(r':(\d+),(\d+)>$', w)
            k += ('<LeftMouse:%s,%s>' % (rc[1], rc[2])) * ch([1, 1, 2]) + ch(['', '<LeftRelease:%s,%s>' % (rc[1], rc[2])])
        elif x < .8: k += ch(['.', '.', '2.', 'u', 'u.', 'j.', 'w.', '<Esc>', 'x', 'ix<Esc>'])
        else: k += m()
    k += ch(['.', '.', '', '<Esc>', 'rZ'])
    return {'text': t, 'keys': ([first] if first else []) + toks(k)}
def gopage():
    t = ''.join(ch(['', 'func f() {', '\tx := 1', '    é( case', '    //x { 日本', '}', 'if x {', '\t\tfoo(', ')', 'switch x {', 'case 1:', 'default']) + '\n' for _ in range(R.randint(1, 30)))
    k = pos() + ch(['i', 'a', 'A', 'I', 'o', 'O', 'gI', 'S', 'cc', 'C', 'R', '3gI', '2i', 'cw'])
    for _ in range(R.randint(1, 7)): k += ch(['<PageUp>', '<PageDown>', '<PageDown>', '{', '}', '{', '}', '<Tab>', '<C-t>', '<C-d>', 'x', ' ', '<CR>', '<Left>', '<Right>', '<Up>', '<Down>', '<Home>', '<End>', '<BS>', ')', ':', '<C-o>j', '<ScrollWheelDown:3,3>'])
    k += '<Esc>' + ch(['', '.', 'u', 'j.', 'u<C-r>'])
    return {'text': t, 'keys': toks(k), 'ext': ch(['.go', '.go', '.go', '.rkt'])}
def undo():
    t = ''.join(ch(['', 'ab cd', '  ab cd ', '\tab', 'x', '    ', 'ab  cd  ', 'é 日本 e\u0301', 'foo bar baz']) + '\n' for _ in range(R.randint(1, 6)))
    k = ''
    for _ in range(R.randint(1, 4)):
        x = R.random()
        k += pos() + pos()
        if x < .5:
            k += ch(['i', 'a', 'A', 'I', 'o', 'O', 'cw', 'S', 'R', 'C', 's', '2i', 'gi', 'cc', '<C-v>jI', '<C-v>j$A', 'vc', 'gI''3o'])
            for _ in range(R.randint(1, 6)): k += ch(['<CR>', '<BS>', '<BS>', '<BS><BS><BS>', '<C-w>', '<C-w>', '<C-u>', '<C-u>', 'x', ' ', 'xy', '<Del>', '<Del><Del>', '<C-t>', '<C-d>', '<Tab>', '<C-o>dd', '<C-o>J', '<C-o>x', '<C-o>u', '<C-r>.', '<Left>', '<Up>', '<Down>'])
            k += '<Esc>'
        else:
            k += ch(['dd', 'J', '3J', 'x', 'p', 'P', 'ddp', 'yyP', '>>', 'Vj>', 'Vjd', 'vjd', 'gqq', 'gqj', 'gJ', 'D', 'rZ', '~', 'g~~', 'dj', 'dk', 'dG', 'dgg', 'yyjp', '<C-v>jd', '<C-v>jrQ', 'Vjp', 'xp', 'ddP', '2dd', '.', 'J.'])
        for _ in range(R.randint(0, 4)): k += ch(['u', 'u', 'u', '<C-r>', 'uu', '2u', 'u<C-r>', '<C-r><C-r>', 'j', 'k', 'gg', 'G', '`.', "'.", 'g;', 'g;', 'g,', '2g;', '`[', '`]', '.', 'x', 'g;rQ', '`.rQ', 'u`.rQ', 'ug;rQ', 'ug;g;rQ', 'ug;g,rQ', '<C-r>`.rQ', '<C-r>g;rQ'])
    k += ch(['u`.rZ', 'ug;rZ', '<C-r>`.rZ', 'u`.', "u'.", 'uu`.rZ', 'ug;g;rZ', 'u<C-r>g;rZ', '', '`.rZ', 'g;rZ'])
    return {'text': t, 'keys': toks(k), **({'ext': ch(['.go', '.rkt'])} if R.random() < .2 else {})}
def ctd():
    t = ''.join(ch(['', '    ', '\t', ' \t  ', '  \t', '\t\t  ', '      \t x', '   x', '\t  if x {', ' ', '          ', '\t \t \t']) + '\n' for _ in range(R.randint(1, 3)))
    k = ''
    for _ in range(R.randint(1, 3)):
        k += pos() + ch(['', '', '%d|' % R.randint(1, 12), '%dl' % R.randint(1, 6)])
        k += ch(['i', 'a', 'A', 'I', 'R', '<C-v>I', '<C-v>jI', '<C-v>A', '<C-v>$A', 'o', 'O', 's', 'cw', 'gi', '2i'])
        for _ in range(R.randint(1, 5)): k += ch(['<C-t>', '<C-t>', '<C-t>', '<C-d>', '<C-d>', '0<C-d>', '^<C-d>', 'x', ' ', '<Tab>', '<BS>', '<Left>', '<Left><Left>', '<Right>', '<Home>', '<CR>', '<C-o>h', '<C-o>2h'])
        k += '<Esc>'
        for _ in range(R.randint(0, 3)): k += ch(['`.', 'g;', 'g;', 'g,', 'u', '<C-r>', '.', 'g;rQ', '`.rQ', 'u`.rQ', '`[', '`]', 'gi', 'gi<Esc>', 'j', 'k'])
    k += ch(['`.rZ', 'g;rZ', 'g;g;rZ', '', 'u`.rZ', '`[rZ', '`]rZ'])
    return {'text': t, 'keys': toks(k), 'ext': ch(['.go', '.go', '.go', '.rkt', '.txt'])}
gen = {'undo': undo, 'ctd': ctd, 'gq': gq, 'enter': enter, 'block': block, 'paste': paste, 'wheel': wheel, 'gopage': gopage}[kind]
cs = [gen() for _ in range(n)]
ws = []
for i in range(0, n, 200): ws += C.nvim(cs[i:i + 200])
def run(d): 
    with ThreadPoolExecutor(3) as x: return list(x.map(lambda c: C.ours(d, c), cs))
gp, gb = run(PR), run(BASE)
known = json.load(open('/tmp/l4/tests/conform-known.json'))
st = {}
out = open('/tmp/rv/pr/%s-%d.jsonl' % (kind, seed), 'w')
for c, w, p, b in zip(cs, ws, gp, gb):
    if w is None or 'lines' not in w: st['nvim none'] = st.get('nvim none', 0) + 1; continue
    sp, sb = C.same(p, w), C.same(b, w)
    kr = C.known_rule(known, c, w=w)
    if not sp and not sb and (p.get('lines'), p.get('cursor')) != (b.get('lines'), b.get('cursor')): st['DIFF both, PR moved'] = st.get('DIFF both, PR moved', 0) + 1
    key = ('same' if sp else 'ERR' if 'error' in p else 'DIFF') + ('/base same' if sb else '/base diff') + (' known' if kr and not sp else '')
    st[key] = st.get(key, 0) + 1
    if not sp: out.write(json.dumps({'c': c, 'tag': key, 'nvim': [w['lines'], w['cursor']], 'ours': [p.get('lines'), p.get('cursor')] if 'error' not in p else p, 'split': C.split(w), 'why': kr and kr['why'][:70], 'base': [b.get('lines'), b.get('cursor')]}, ensure_ascii=False) + '\n')
print(kind, seed, n, json.dumps(st, sort_keys=True))
