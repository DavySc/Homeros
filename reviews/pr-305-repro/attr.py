import sys, json, random, os
from concurrent.futures import ThreadPoolExecutor
p='/home/claude/exp/tools/conform.py'
src = open(p).read().replace("if __name__ == '__main__': main()", '')
g = {'__name__': 'conform', '__file__': p}; exec(compile(src, p, 'exec'), g)
known = json.load(open('/home/claude/exp/tests/conform-known.json'))
stream, n, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
r = random.Random(seed); cases = [g['gen_' + stream](r) for _ in range(n)]
want = g['nvim'](cases)
with ThreadPoolExecutor(4) as x:
    a = list(x.map(lambda c: g['ours'](os.environ.get('A','./drv_pr4'), c), cases)); b = list(x.map(lambda c: g['ours'](os.environ.get('B','./drv_324'), c), cases))
out = []
for c, w, p4, p3 in zip(cases, want, a, b):
    d4, d3 = not g['same'](p4, w), not g['same'](p3, w)
    if not d4 and not d3: continue
    k = g['known_rule'](known, c)
    out.append(dict(c, nvim=w, pr=p4, on324=p3, pr_differs=d4, on324_differs=d3, known=k['why'][:60] if k else None))
json.dump(out, open('attr-%s-%d.json' % (stream, seed), 'w', errors='replace'), ensure_ascii=False)
import collections
print(stream, n, seed, collections.Counter((o['pr_differs'], o['on324_differs'], bool(o['known'])) for o in out))
for o in out:
    if o['pr_differs'] and not o['known']: print(' UNKNOWN on PR; 324 differs:', o['on324_differs'], '| g-/g+ in keys:', any(k in ('g-','g+') for k in o['keys']), '|', ' '.join(o['keys'])[:200])
    if o['pr_differs'] and not o['on324_differs']: print(' ONLY PR differs, known:', o['known'], '|', ' '.join(o['keys'])[:200])
