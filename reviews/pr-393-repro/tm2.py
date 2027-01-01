# tm2.py CASES [DRV]: tm.py in 4 threads; lines without a mouse key run too; compares text, cursor and cursors (not the view)
import sys, re, json, os
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ.setdefault('NVIM', '/tmp/n13/nvim-linux-x86_64/bin/nvim')
import conform as C
drv = sys.argv[2] if len(sys.argv) > 2 else '/tmp/rv/drv'
cs = []
for l in open(sys.argv[1]):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    t, k = l.split(' | ', 1)
    cs.append((k, {'text': t.replace('\\n', '\n').replace('\\t', '\t'), 'keys': re.findall('<[^<>]+>|.', k), 'mc': 1}))
def one(x):
    k, c = x
    try:
        w = C.nvim1([dict(c, keys=['<Cmd>set nu rnu<CR><Cmd>redraw!<CR>' + (C.mouse_feed(c['keys']) or ''.join(c['keys']))])])[0]
    except Exception as e: w = {'crashed': repr(e)}
    try: g = C.ours(drv, c)
    except Exception as e: g = {'error': repr(e)}
    return k, c, w, g
bad = 0
with ThreadPoolExecutor(4) as x:
    for k, c, w, g in x.map(one, cs):
        ok = 'crashed' not in w and 'error' not in g and all(g.get(f) == w.get(f) for f in ('lines', 'cursor', 'mc'))
        bad += not ok
        print(('SAME ' if ok else 'DIFF ') + json.dumps(c['text'], ensure_ascii=False) + ' | ' + k)
        if not ok:
            print('   nvim', w.get('lines'), w.get('cursor'), w.get('mc'), w if 'crashed' in w else '')
            print('   ours', g.get('lines'), g.get('cursor'), g.get('mc'), g if 'error' in g else '')
print('%d cases, %d differ' % (len(cs), bad))
