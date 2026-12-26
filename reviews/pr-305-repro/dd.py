#!/usr/bin/env python3
# usage: dd.py CONFORM_PY DRV_A DRV_B STREAM N SEED : cases where two drivers differ (no Neovim), first few shown
import sys, json, random, os
from concurrent.futures import ThreadPoolExecutor
src = open(sys.argv[1]).read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': os.path.abspath(sys.argv[1])}
exec(compile(src, sys.argv[1], 'exec'), g)
r = random.Random(int(sys.argv[6]))
cases = [g['gen_' + sys.argv[4]](r) for _ in range(int(sys.argv[5]))]
with ThreadPoolExecutor(4) as x:
    a = list(x.map(lambda c: g['ours'](sys.argv[2], c), cases))
    b = list(x.map(lambda c: g['ours'](sys.argv[3], c), cases))
d = [(c, p, q) for c, p, q in zip(cases, a, b) if p != q]
print('%s vs %s, %s: %d of %d differ' % (sys.argv[2], sys.argv[3], sys.argv[4], len(d), len(cases)))
for c, p, q in sorted(d, key=lambda t: len(t[0]['keys']))[:2]:
    print('  text=%s keys=%s\n   A %s\n   B %s' % (json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), str(p)[:300], str(q)[:300]))
