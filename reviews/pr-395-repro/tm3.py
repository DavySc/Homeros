# tm3.py CASES [DRV...]: each line "text | keys" in Neovim 0.13.0 (tools/conform.py's own mouse feed,
# numbers shown, screen drawn first) and in each driver (default: the head b98f4b97, the first pass's head 5c336c00 and the base c90e2411); a letter a driver: N = as Neovim, d = differs
import sys, re, json, os
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ.setdefault('NVIM', '/tmp/n13/nvim-linux-x86_64/bin/nvim')
import conform as C
from concurrent.futures import ThreadPoolExecutor
C.CODES.update({'<Space>':32})
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
drvs = sys.argv[2:] or ['/tmp/rv/drv', '/tmp/rv/drv1', '/tmp/rv/drvbase']
NAMES = ['head', 'prev', 'base'] if len(sys.argv) < 3 else [os.path.basename(d) for d in drvs]
cases = []
for l in open(sys.argv[1]):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    t, k = l.split(' | ', 1)
    cases.append({'text': t.replace('\\n', '\n').replace('\\t', '\t').replace('\\x04', '\x04').replace('\\x05', '\x05'), 'keys': re.findall('<[^<>]+>|.', k), 'mc': 1})
def one(c):
    f = C.mouse_feed(c['keys'])
    try: w = C.nvim1([dict(c, keys=['<Cmd>set nu rnu<CR><Cmd>redraw!<CR>' + f])])[0] if f else C.nvim([c])[0]
    except Exception as e: w = {'crashed': repr(e)[:200]}
    return w, [C.ours(d, c) for d in drvs]
def show(r):
    if 'error' in r: return 'ERROR %s %s' % (r['error'], (r.get('stderr') or b'')[-300:] if os.environ.get('V') else '')
    if 'crashed' in r: return 'NVIM-NO-ANSWER %s' % str(r)[:200]
    L = r.get('lines') or []
    if len(L) > 8: L = {i + 1: l for i, l in enumerate(L) if i >= len(ORIG) or l != ORIG[i]}; L = dict(list(L.items())[:3] + ([('...', len(L))] if len(L) > 3 else []))   # a long text: the first changed lines
    return '%s%s cur %s mc %s' % (json.dumps(L, ensure_ascii=False), ' (%d lines)' % len(r['lines']) if len(r.get('lines') or []) > 8 else '', r.get('cursor'), r.get('mc'))
with ThreadPoolExecutor(3) as x: res = list(x.map(one, cases))
for c, (w, gs) in zip(cases, res):
    m = ''.join('N' if 'crashed' not in w and 'error' not in g and C.same(dict(g, view=w.get('view')), w) else 'd' for g in gs)
    ORIG = c['text'].split('\n')
    t = json.dumps(c['text'], ensure_ascii=False)[1:-1]
    print(m + ' ' + (t if len(t) < 80 else t[:30] + '...(%d lines)' % (len(ORIG) - 1)) + ' | ' + ''.join(c['keys']))
    if 'd' in m or os.environ.get('V'):
        print('     nvim ' + show(w))
        for n, g in zip(NAMES, gs): print('     %s ' % n + show(g))
