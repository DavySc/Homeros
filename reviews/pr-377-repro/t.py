# t.py CASES [DRV]: each line "text | keys" (text with \n escapes) in Neovim 0.13 and the driver, cursors compared
import sys, re, json, os
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ.setdefault('NVIM', '/tmp/n13/nvim-linux-x86_64/bin/nvim')
import conform as C
C.CODES.update({'<Space>':32,'<C-n>':14,'<C-j>':10,'<C-c>':3})
drv = sys.argv[2] if len(sys.argv) > 2 else '/tmp/rv/drv'
cases = []
for l in open(sys.argv[1]):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    t, k = l.split(' | ', 1)
    cases.append({'text': t.encode().decode('unicode_escape').encode('latin1').decode('utf8') if '\\x' in t else t.replace('\\n', '\n').replace('\\t', '\t'), 'keys': re.findall('<[^<>]+>|.', k), 'mc': 1})
want = C.nvim(cases)
from concurrent.futures import ThreadPoolExecutor
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda c: C.ours(drv, c), cases))
bad = 0
for c, w, g in zip(cases, want, got):
    ok = 'crashed' not in w and C.same(g, w)
    bad += not ok
    print(('SAME ' if ok else 'DIFF ') + json.dumps(c['text'], ensure_ascii=False) + ' | ' + ''.join(c['keys']))
    if not ok or os.environ.get('V'):
        print('   nvim', w.get('lines'), w.get('cursor'), w.get('mc'), w if 'crashed' in w else '')
        print('   ours', g.get('lines'), g.get('cursor'), g.get('mc'), g if 'error' in g else '')
print('%d cases, %d differ' % (len(cases), bad))
