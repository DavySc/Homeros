import sys, random, json, re
sys.path.insert(0, "/home/claude/rv")
import conform_mod as conform
known = json.load(open('tests/conform-known.json'))
new = known[-1]
tot = {'.go': 0, '.rkt': 0, '': 0}; hit = dict(tot)
for seed in range(1, 21):
    r = random.Random(seed)
    cases = [conform.gen_case(r) for _ in range(1000)]
    rg = random.Random(seed * 7919 + 2)
    cases += [conform.gen_case(rg, '.go') for _ in range(100)]
    for c in cases:
        e = c.get('ext', '')
        tot[e] += 1
        hit[e] += conform.known_rule([new], c) is new
print(tot, hit)
