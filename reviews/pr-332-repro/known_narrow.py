import sys, json, random, re
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
known = json.load(open('tests/conform-known.json')); new = known[-1]; others = known[:-1]
cases = []
for seed in range(9001, 9011):
    r = random.Random(seed * 7919 + 2)
    cases += [k for k in (c.gen_case(r, '.go') for _ in range(1000)) if c.known_rule([new], k)]
print(len(cases), 'of 10000 Go cases match the new rule')
want = c.nvim(cases)
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda k: c.ours('build/san/conform_drv', k), cases))
diff = [k for k, w, g in zip(cases, want, got) if not c.same(g, w) and not c.known_rule(others, k)]
print(len(diff), 'of them differ (and match no older rule)')
for k in diff: print(json.dumps(k, ensure_ascii=False))
for alt in [r'<C-v>[^=<]{1,12}=', r'<C-v>([0-9]*[A-Za-z$^|{}()\[\]]{1,2}){1,3}=', r'<C-v>[^=<]{1,60}=']:
    print(alt, sum(bool(re.search(alt, ''.join(k['keys']))) for k in cases), 'match,', sum(bool(re.search(alt, ''.join(k['keys']))) for k in diff), 'of the differing')
