import sys, json, random
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
drv = 'build/san/conform_drv'
known = json.load(open('tests/conform-known.json'))
seed = int(sys.argv[1])
r = random.Random(seed * 7919 + 2)
cases = [c.gen_case(r, '.go') for _ in range(1000)]
want = c.nvim(cases)
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda k: c.ours(drv, k), cases))
out = []
def differs(k):
    w = c.nvim([k])[0]; g = c.ours(drv, k); return not c.same(g, w), w, g
for k, w, g in zip(cases, want, got):
    if c.same(g, w) or ('error' not in g and c.known_rule(known, k)): continue
    keys = k['keys'][:]
    # shorten from the end, then drop single keys
    while len(keys) > 1 and differs(dict(k, keys=keys[:-1]))[0]: keys = keys[:-1]
    i = 0
    while i < len(keys):
        t = dict(k, keys=keys[:i] + keys[i+1:])
        try: d = differs(t)[0]
        except Exception: d = False
        if d: keys = t['keys']
        else: i += 1
    s = dict(k, keys=keys)
    res = {'orig': k, 'small': s}
    for e in ('.go', '.txt', '.rkt'):
        d, w2, g2 = differs(dict(s, ext=e)); res[e] = [d, w2, g2]
    res['rule'] = (c.known_rule(known, s) or {}).get('why', '')[:60]
    out.append(res)
json.dump(out, open('/home/claude/rv/diffs-%d.json' % seed, 'w'), ensure_ascii=False, indent=1)
for o in out:
    print(json.dumps(o['small'], ensure_ascii=False)); print(' rule:', o['rule'])
    for e in ('.go', '.txt', '.rkt'): print(' ', e, 'DIFF' if o[e][0] else 'same', '\n    nvim', json.dumps(o[e][1], ensure_ascii=False)[:160], '\n    ours', json.dumps(o[e][2], ensure_ascii=False)[:160])
