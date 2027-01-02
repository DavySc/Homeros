# tm.py CASES [DRV]: as t.py, for cases with clicks or the wheel at cursors: conform.py's --mc feed takes no mouse key, so
# Neovim gets conform.py's own mouse feed (a pointer move in a <Cmd>, then the key) as typed keys, with numbers shown and the screen drawn first
import sys, re, json, os
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ.setdefault('NVIM', '/tmp/n13/nvim-linux-x86_64/bin/nvim')
import conform as C
drv = sys.argv[2] if len(sys.argv) > 2 else '/tmp/rv/drv'
bad = n = 0
for l in open(sys.argv[1]):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    t, k = l.split(' | ', 1)
    c = {'text': t.replace('\\n', '\n').replace('\\t', '\t'), 'keys': re.findall('<[^<>]+>|.', k), 'mc': 1}
    w = C.nvim1([dict(c, keys=['<Cmd>set nu rnu<CR><Cmd>redraw!<CR>' + C.mouse_feed(c['keys'])])])[0]
    g = C.ours(drv, c)
    ok = 'crashed' not in w and C.same(g, w)
    bad += not ok; n += 1
    print(('SAME ' if ok else 'DIFF ') + json.dumps(c['text'], ensure_ascii=False) + ' | ' + k)
    if not ok or os.environ.get('V'):
        print('   nvim', w.get('lines'), w.get('cursor'), w.get('mc'), w if 'crashed' in w else '')
        print('   ours', g.get('lines'), g.get('cursor'), g.get('mc'), g if 'error' in g else '')
print('%d cases, %d differ' % (n, bad))
