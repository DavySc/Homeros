# all mouse-case differences of a seed, with which known rule (if any) matches
import sys, json, random, os
from concurrent.futures import ThreadPoolExecutor
src = open('tools/conform.py').read().replace('\nmain()', '\n')
C = type(sys)('C'); C.__dict__['__file__'] = os.path.abspath('tools/conform.py'); exec(compile(src, 'conform', 'exec'), C.__dict__)
drv, n, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
known = json.load(open('tests/conform-known.json'))
rm = random.Random(seed * 7919 + 1)
cases = [C.gen_mouse(rm) for _ in range(n // 5)]
want = C.nvim(cases)
with ThreadPoolExecutor(os.cpu_count()) as x: got = list(x.map(lambda c: C.ours(drv, c), cases))
out = []
for c, w, g in zip(cases, want, got):
    if C.same(g, w): continue
    k = C.known_rule(known, c)
    out.append({'rule': known.index(k) if k else None, 'case': c, 'nvim': w, 'ours': g})
json.dump(out, open('/tmp/rv/diffs-%d.json' % seed, 'w'), ensure_ascii=True)
from collections import Counter
print(seed, len(cases), 'differ', len(out), Counter(d['rule'] for d in out))
