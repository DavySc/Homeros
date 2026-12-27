#!/usr/bin/env python3
"""feedcmp.py DRIVER NEW_CONFORM OLD_CONFORM N SEED...: for each generated mouse
case whose Neovim feed differs between the old and new mouse_feed(), run Neovim
with both and the driver, and say which side the driver agrees with."""
import sys, json, os, random
from concurrent.futures import ThreadPoolExecutor
def load(p):
    src = open(p).read()
    assert src.rstrip().endswith('main()')
    g = {'__name__': 'c'}
    exec(compile(src.rstrip()[:-len('main()')], p, 'exec'), g)
    return g
drv, new, old, n = sys.argv[1], load(sys.argv[2]), load(sys.argv[3]), int(sys.argv[4])
out = open(os.environ.get('OUT', '/dev/null'), 'a')
tot = dict(cases=0, feeddiff=0, nvimdiff=0, old_ok=0, new_ok=0, both_bad=0)
for seed in map(int, sys.argv[5:]):
    rm = random.Random(seed * 7919 + 1)
    cases = [new['gen_mouse'](rm) for _ in range(n)]
    d = [c for c in cases if new['mouse_feed'](c['keys']) != old['mouse_feed'](c['keys'])]
    tot['cases'] += n; tot['feeddiff'] += len(d)
    with ThreadPoolExecutor(4) as x:
        wn = list(x.map(lambda c: new['nvim1']([dict(c, feed=new['mouse_feed'](c['keys']))])[0], d))
        wo = list(x.map(lambda c: new['nvim1']([dict(c, feed=old['mouse_feed'](c['keys']))])[0], d))
        g = list(x.map(lambda c: new['ours'](drv, c), d))
    for c, a, b, o in zip(d, wn, wo, g):
        if a == b: continue
        tot['nvimdiff'] += 1
        sn, so = new['same'](o, a), new['same'](o, b)
        tot['new_ok' if sn and not so else 'old_ok' if so and not sn else 'both_bad'] += 1
        out.write(json.dumps(dict(seed=seed, case=c, new=a, old=b, ours=o, new_ok=sn, old_ok=so, known=bool(new['known_rule'](json.load(open('tests/conform-known.json')), c))), ensure_ascii=False) + '\n')
    print(seed, tot, flush=True)
