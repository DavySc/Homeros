import sys, json, random
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
drv, n, seeds = sys.argv[1], int(sys.argv[2]), [int(x) for x in sys.argv[3:]]
known = json.load(open('tests/conform-known.json'))
for seed in seeds:
    r = random.Random(seed * 7919 + 2)
    cases = [c.gen_case(r, '.go') for _ in range(n)]
    want = c.nvim(cases)
    with ThreadPoolExecutor(4) as x: got = list(x.map(lambda k: c.ours(drv, k), cases))
    bad = kn = 0
    for k, w, g in zip(cases, want, got):
        if c.same(g, w): continue
        rule = None if 'error' in g else c.known_rule(known, k)
        if rule: kn += 1; print('KNOWN', rule['why'][:50], json.dumps(k, ensure_ascii=False)[:200])
        else: bad += 1; print('DIFF', json.dumps(k, ensure_ascii=False)[:400], '\n nvim', json.dumps(w, ensure_ascii=False)[:200], '\n ours', json.dumps(g, ensure_ascii=False)[:200])
    print('seed', seed, n, 'Go cases:', bad, 'differ,', kn, 'known')
