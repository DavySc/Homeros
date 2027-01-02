# mine.py KIND SEED N: random cases against Neovim on PR 412's head (/tmp/l4), its base b7ca8ba7 (/tmp/lb)
# and the head with a log of add < 0 in insert_block_done() (/tmp/lx, aborts on add < -1)
import sys, re, random, json
sys.path.insert(0, '/tmp/l4/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
kind, seed, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
R = random.Random(seed); ch = R.choice
def toks(s): return re.findall('<[^<>]+>|g;|g,|.', s, re.S)
def blk():
    ls = ['\t\t  ', ' \t  ', '\t', '\t\t', '  ', '    ', '\t x', '\t\tab', ' \t \t', '', 'ab', '\t  \t', '        ', 'a\tb', '\t\t  cd']
    t = ''.join(ch(ls) + '\n' for _ in range(R.randint(1, 4)))
    k = ch(['', 'f ', '$', 'l', '2l', '3l', 'w', 'f\t', '4|', '9|', '12|', 'j', 'G$'])
    k += '<C-v>' + ''.join(ch(['j', 'j', 'l', 'h', '$', 'k', 'G', 'o', '2l']) for _ in range(R.randint(0, 3)))
    k += ch(['A', 'A', 'A', '$A', 'I', 'c', 's'])
    for _ in range(R.randint(1, 7)):
        k += ch(['x', 'xy', '<BS>', '<BS>', '<Right>', '<Right>', '<Left>', '^', '0', '<C-d>', '<C-d>', '<C-d>', '<C-t>', '<Home>', '<End>', ' ', '<Tab>', '<Del>', '<C-u>', '<C-w>', '<Right><Right>'])
    k += '<Esc>' + ch(['', '', '', 'u', '.', 'gvd', 'u<C-r>', 'rZ', 'j.'])
    c = {'text': t, 'keys': toks(k)}
    if R.random() < .5: c['ext'] = ch(['.go', '.txt', '.rkt'])
    return c
def blk2():
    ls = ['\t\t  ', ' \t  ', '\t  ', '\t\t ', '  ', ' ', '\t\t  ab', '\t ', ' \t ', '\t\t   ', '', '\t']
    t = ''.join(ch(ls) + '\n' for _ in range(R.randint(1, 3)))
    k = ch(['f ', 'f ', '$', 'f ;', '2|', '3|', '$h', 'f l']) + '<C-v>' + ''.join(ch(['j', 'j', 'l', '$', 'h']) for _ in range(R.randint(0, 2))) + ch(['A', 'A', 'A', '$A', 'I'])
    for _ in range(R.randint(2, 6)):
        k += ch(['x', 'x', 'xy', '<BS>', '<BS>', '<Right>', '<Right>', '<Left>', '^<C-d>', '^<C-d>', '0<C-d>', '<C-d>', '<C-d>', '<C-t>', ' ', '<Del>', '<C-u>', '<C-w>', '<End>'])
    k += '<Esc>' + ch(['', '', '', 'u', '.', 'gvd', 'u<C-r>', 'rZ', 'j.', 'ug;', 'g;'])
    c = {'text': t, 'keys': toks(k)}
    if R.random() < .5: c['ext'] = ch(['.go', '.txt', '.rkt'])
    return c
def join():
    ls = ['', '', 'ab', 'cd', 'x', '  ef', 'ab cd', '\tq', ' ']
    t = ''.join(ch(ls) + '\n' for _ in range(R.randint(2, 6)))
    k = ''
    def p(): return ch(['', 'j', 'j', 'k', 'gg', 'G', '$', '0', 'w', 'jj', 'l'])
    for _ in range(R.randint(0, 3)): k += p() + p() + ch(['ix<Esc>', 'rQ', 'ay<Esc>', 'x', '~', 'ox<Esc>', 'dd', 'Ox<Esc>'])
    for _ in range(R.randint(1, 2)):
        k += p() + p()
        x = R.random()
        if x < .45:
            k += ch(['A', 'I', 'i', 'a', 'gI', 'o', 'S', 'cc'])
            for _ in range(R.randint(1, 5)): k += ch(['<C-u>', '<C-u>', '<BS>', '<BS>', '<BS><BS>', '<C-w>', '<Del>', '<Del><Del>', 'x', '<Home>', '<End>', '<Left>', '<CR>', '<Up>', '<Down>'])
            k += '<Esc>'
        else: k += ch(['J', 'J', '3J', 'gJ', '3gJ', 'VjJ', 'Vjjgq', 'gqj', 'vjd', 'v$d', 'vjjd', 'd}', 'dw', 'J.', 'vjc<Esc>', 'vjx', 'VjgJ', 'vjJ', 'dvj', 'vjrQ', 'vjp', 'gqq', 'xJ', 'dj'])
        for _ in range(R.randint(1, 4)): k += ch(['u', 'u', 'u', '<C-r>', 'uu', 'u<C-r>u', 'g;', 'g;', 'g,', '2g;', '3g;', '`.', 'j', 'k', 'ix<Esc>', '.', "''", '`[', '`]'])
    k += ch(['g;rZ', 'g;g;rZ', 'g;g;g;rZ', '2g;rZ', '3g;rZ', 'g;g,rZ', '`.rZ', "''rZ", '<C-o>rZ', 'g;g;', 'g;'])
    c = {'text': t, 'keys': toks(k)}
    if R.random() < .3: c = dict(c, keys=['<C-w>s'] + c['keys'] + ['<C-w>w', ch(['g;', 'rZ', "''", '`.'])])
    return c
gen = {'blk': blk, 'blk2': blk2, 'join': join}[kind]
cs = [gen() for _ in range(n)]
ws = []
for i in range(0, n, 200): ws += C.nvim(cs[i:i + 200])
def run(d):
    with ThreadPoolExecutor(3) as x: return list(x.map(lambda c: C.ours('/tmp/%s/build/san/conform_drv' % d, c), cs))
gp, gb, gx = run('l4'), run('lb'), run('lx')
known = json.load(open('/tmp/l4/tests/conform-known.json'))
st = {}
out = open('/tmp/rv/out/%s-%d.jsonl' % (kind, seed), 'w')
for c, w, p, b, x in zip(cs, ws, gp, gb, gx):
    if w is None or 'lines' not in w: st['nvim none'] = st.get('nvim none', 0) + 1; continue
    sp, sb = C.same(p, w), C.same(b, w)
    kr = C.known_rule(known, c, w=w)
    key = ('same' if sp else 'ERR' if 'error' in p else 'DIFF') + ('/base same' if sb else '/base ERR' if 'error' in b else '/base diff') + (' known' if kr and not sp else '')
    if not sp and not sb and 'error' not in b and 'error' not in p and (p.get('lines'), p.get('cursor')) != (b.get('lines'), b.get('cursor')): key += ' PRmoved'
    if 'error' in x and 'error' not in p: key += ' XABORT'
    st[key] = st.get(key, 0) + 1
    if not sp or 'error' in b: out.write(json.dumps({'c': c, 'tag': key, 'nvim': [w['lines'], w['cursor']], 'ours': [p.get('lines'), p.get('cursor')] if 'error' not in p else str(p)[-300:], 'base': [b.get('lines'), b.get('cursor')] if 'error' not in b else 'ERR'}, ensure_ascii=False) + '\n')
print(kind, seed, n, json.dumps(st, sort_keys=True))
