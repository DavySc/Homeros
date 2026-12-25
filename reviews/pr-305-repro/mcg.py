# g-/g+ with multiple cursors: the differing cases, and the same cases with u / <C-r> in their place
import json, random, sys
from concurrent.futures import ThreadPoolExecutor
p, A, n, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
g = {'__name__': 'conform', '__file__': p}; exec(compile(open(p).read(), p, 'exec'), g)
r = random.Random(seed); cases = [c for c in (g['gen_mc'](r) for _ in range(n)) if any(k in ('g-', 'g+') for k in c['keys'])]
def run(cs):
    w = g['nvim'](cs)
    with ThreadPoolExecutor(4) as x: a = list(x.map(lambda c: g['ours'](A, c), cs))
    return [(c, w_, a_) for c, w_, a_ in zip(cs, w, a)]
d = [t for t in run(cases) if 'crashed' not in t[1] and not g['same'](t[2], t[1])]
sub = [dict(c, keys=[{'g-': 'u', 'g+': '<C-r>'}.get(k, k) for k in c['keys']]) for c, _, _ in d]
ds = [t for t in run(sub) if 'crashed' not in t[1] and not g['same'](t[2], t[1])]
cur = lambda c: any(k.endswith('Q') for k in c['keys'][:max(i for i, k in enumerate(c['keys']) if k in ('g-', 'g+'))])
print('%d cases with g-/g+, %d differ (%d of them place a cursor before the g key); with u/<C-r> instead %d of those differ' % (len(cases), len(d), sum(cur(t[0]) for t in d), len(ds)))
json.dump([{'case': c, 'nvim': w, 'ours': a} for c, w, a in d], open('mcg-%d.json' % seed, 'w'), ensure_ascii=False, indent=1)
for c, w, a in sorted(d, key=lambda t: len(t[0]['keys']))[:5]: print(json.dumps(c, ensure_ascii=False), '\n nvim', w, '\n ours', a)
