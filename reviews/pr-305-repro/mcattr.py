# multi-cursor cases against Neovim 0.13 ($NVIM) on two drivers: which differences are whose
import json, random, sys
from concurrent.futures import ThreadPoolExecutor
p, A, B, n, seed = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
g = {'__name__': 'conform', '__file__': p}; exec(compile(open(p).read(), p, 'exec'), g)
r = random.Random(seed); cases = [g['gen_mc'](r) for _ in range(n)]
want = g['nvim'](cases)
with ThreadPoolExecutor(4) as x:
    a = list(x.map(lambda c: g['ours'](A, c), cases)); b = list(x.map(lambda c: g['ours'](B, c), cases))
same = g['same']
G = lambda c: any(k in ('g-', 'g+') for k in c['keys'])
rows = [(c, w, x_, y) for c, w, x_, y in zip(cases, want, a, b) if 'crashed' not in w]
da = [t for t in rows if not same(t[2], t[1])]; db = [t for t in rows if not same(t[3], t[1])]
onlyA = [t for t in da if same(t[3], t[1])]; onlyB = [t for t in db if same(t[2], t[1])]
print('%d cases, %d compared; A differs %d (%d with g-/g+), B differs %d (%d with g-/g+)' % (n, len(rows), len(da), sum(G(t[0]) for t in da), len(db), sum(G(t[0]) for t in db)))
print('cases with g-/g+: %d; A differs only: %d (%d with g-/g+); B differs only: %d (%d with g-/g+)' % (sum(G(t[0]) for t in rows), len(onlyA), sum(G(t[0]) for t in onlyA), len(onlyB), sum(G(t[0]) for t in onlyB)))
json.dump([{'case': c, 'nvim': w, 'A': x_, 'B': y} for c, w, x_, y in onlyA], open('mcattr-onlyA-%d.json' % seed, 'w'), ensure_ascii=False, indent=1)
for c, w, x_, y in sorted(onlyA, key=lambda t: len(t[0]['keys']))[:4]: print(json.dumps(c, ensure_ascii=False), '\n nvim', w, '\n A   ', x_, '\n B   ', y)
