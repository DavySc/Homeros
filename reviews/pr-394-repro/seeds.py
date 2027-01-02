# seeds.py DRV A B: for each SEED in A..B, the 200 gen_star cases `make conform SEED=` runs (CONFORM_N 2000: Random(SEED * 7919 + 7), n // 10)
import sys, json, random
sys.path.insert(0, '/home/claude/x394/tools')
import conform
drv = sys.argv[1]
known = json.load(open('/home/claude/x394/tests/conform-known.json'))
for seed in range(int(sys.argv[2]), int(sys.argv[3]) + 1):
    rm = random.Random(seed * 7919 + 7)
    cs = [conform.gen_star(rm) for _ in range(200)]
    want = conform.nvim(cs)
    bad = []
    for c, w in zip(cs, want):
        g = conform.ours(drv, c)
        if ('error' in g or not conform.same(g, w)) and not conform.known_rule(known, c, w=w): bad.append(c)
    print('SEED=%d: %d of 200 differ, not known' % (seed, len(bad)), flush=True)
    for c in bad[:2]: print('   text=%s keys=%s' % (json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'])))
