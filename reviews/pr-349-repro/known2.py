import sys, json, re, random, os
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0,'/home/claude/rv/out/pr-349-repro')
def load(p):
    src = open(p).read(); g = {'__name__': 'c'}
    exec(compile(src.rstrip()[:-len('main()')], p, 'exec'), g); return g
c = load('tools/conform.py')
known = json.load(open('tests/conform-known.json'))
new = [k for k in known if 'autoindent pending' in k['why']][0]
old = json.loads(open('/home/claude/rv/oldentry.json').read())
drv, n = sys.argv[1], int(sys.argv[2])
tot = dict(cases=0, new=0, old=0, new_first=0, new_differ=0, new_same=0)
out = open('/home/claude/rv/known2.jsonl','a')
for seed in map(int, sys.argv[3:]):
    rm = random.Random(seed * 7919 + 1)
    cases = [c['gen_mouse'](rm) for _ in range(n)]
    tot['cases'] += n
    m = []
    for x in cases:
        a = c['known_rule']([new], x); b = c['known_rule']([old], x)
        tot['new'] += bool(a); tot['old'] += bool(b)
        if a and c['known_rule'](known, x) is new: tot['new_first'] += 1; m.append(x)
    with ThreadPoolExecutor(4) as ex:
        w = list(ex.map(lambda x: c['nvim1']([dict(x, feed=c['mouse_feed'](x['keys']))])[0], m))
        g = list(ex.map(lambda x: c['ours'](drv, x), m))
    for x, a, b in zip(m, w, g):
        s = c['same'](b, a)
        tot['new_same' if s else 'new_differ'] += 1
        out.write(json.dumps(dict(seed=seed, case=x, same=s, nvim=a, ours=b), ensure_ascii=False) + '\n')
    print(seed, tot, flush=True)
