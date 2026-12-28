# onerule.py TREE WHY-PREFIX SEEDS N: the random cases one known rule covers, run against Neovim; prints those that differ
import sys, json, random
from concurrent.futures import ThreadPoolExecutor
tree, why, seeds, n = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
sys.path.insert(0, tree + '/tools')
import conform as c
known = json.load(open(tree + '/tests/conform-known.json'))
k = [x for x in known if x['why'].startswith(why)][0]; rest = [x for x in known if x is not k]
cases = []
for seed in range(8001, 8001 + seeds):
    r = random.Random(seed)
    cases += [c.gen_case(r) for _ in range(n)]
    for i, (f, d) in enumerate([(c.gen_mouse, 5), (c.gen_macro, 5), (c.gen_code, 5), (c.gen_line, 10)], 1):
        rm = random.Random(seed * 7919 + i); cases += [f(rm) for _ in range(n // d)]
    rm = random.Random(seed * 7919 + 5); cases += [c.gen_case(rm, '.go') for _ in range(n // 10)]
m = [x for x in cases if c.known_rule([k], x)]
print(len(cases), 'cases,', len(m), 'covered by the rule', k['keys'], flush=True)
want = c.nvim(m)
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda q: c.ours(tree + '/build/san/conform_drv', q), m))
d = [dict(q, nvim=w, ours=g) for q, w, g in zip(m, want, got) if 'crashed' not in w and not c.same(g, w)]
alone = [q for q in d if not c.known_rule(rest, q)]
print(len(d), 'differ,', len(alone), 'by no other rule')
json.dump(alone, open('onerule-found.json', 'w'))
for q in alone: print(' ', json.dumps({x: q[x] for x in ('text', 'keys', 'ext') if x in q}, ensure_ascii=False)[:400])
