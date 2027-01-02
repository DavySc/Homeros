# star.py DRV N SEED [macro]: N cases of the PR's gen_star against live nvim; with "macro", the same keys recorded into q and run once more with @q
import sys, json, random
sys.path.insert(0, '/home/claude/x394/tools')  # the tree's own conform.py: gen_star is the head's
import conform
drv, n, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
r = random.Random(seed)
cs = [conform.gen_star(r) for _ in range(n)]
if len(sys.argv) > 4:
    for c in cs: c['keys'] = ['q', 'q'] + c['keys'] + ['q', '@', 'q']
want = conform.nvim(cs)
bad = 0
for c, w in zip(cs, want):
    g = conform.ours(drv, c)
    if 'error' in g or not conform.same(g, w):
        bad += 1
        if bad <= 6: print('DIFF text=%s keys=%s\n  nvim %s %s\n  ours %s %s' % (json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys']), w.get('cursor'), w.get('lines'), g.get('cursor', g), g.get('lines')))
print('%d cases (seed %d%s): %d differ' % (n, seed, ', in a macro' if len(sys.argv) > 4 else '', bad))
