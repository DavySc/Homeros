# run.py CASES.json TREE...: each case in Neovim and in each tree's driver
import sys, json
sys.path.insert(0, sys.argv[2] + '/tools')
import conform as c
cases = json.load(open(sys.argv[1]))
want = c.nvim(cases)
for k, w in zip(cases, want):
    print(json.dumps(k, ensure_ascii=False)[:300]); print('   nvim', w.get('lines'), w.get('cursor'), w.get('view'))
    for t in sys.argv[2:]:
        g = c.ours(t + '/build/san/conform_drv', k)
        print('   %s %s' % (t.split('/')[-1], 'SAME' if c.same(g, w) else 'DIFFER %r %r %r' % (g.get('lines'), g.get('cursor') or g, g.get('view'))))
