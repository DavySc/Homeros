# seeds.py SEED...: the author's runs again (N 450, so 720 sequences a seed): which differing
# cases does the new list cover that the old one did not, and by which entry?
import json, random, subprocess, sys
sys.path.insert(0, '/home/claude/pr344/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
new = json.load(open('/home/claude/pr344/tests/conform-known.json'))
old = json.loads(subprocess.run(['git', '-C', '/home/claude/pr344', 'show', 'f2c80584:tests/conform-known.json'], capture_output=True, text=True).stdout)
res = []
for seed in map(int, sys.argv[1:]):
    r = random.Random(seed); n = 450
    cases = [C.gen_case(r) for _ in range(n)]
    for i, g in enumerate((C.gen_mouse, C.gen_macro, C.gen_code)):
        rm = random.Random(seed * 7919 + 1 + i); cases += [g(rm) for _ in range(n // 5)]
    want = C.nvim(cases)
    with ThreadPoolExecutor(3) as x: got = list(x.map(lambda c: C.ours('/home/claude/r344/drv-pr', c), cases))
    d = [(c, w, g) for c, w, g in zip(cases, want, got) if 'crashed' not in w and not C.same(g, w)]
    un = [c for c, w, g in d if not C.known_rule(new, c)]
    print('seed %d: %d cases, %d differ, %d not known' % (seed, len(cases), len(d), len(un)), flush=True)
    for c, w, g in d:
        k = C.known_rule(new, c)
        if k and not C.known_rule(old, c):
            print('   new list only: %s | %s | %s %s' % (k['keys'][:40], json.dumps(c['text'], ensure_ascii=False)[:60], ' '.join(c['keys']), c.get('ext', '')), flush=True)
            res.append({'rule': k['keys'], 'case': c, 'nvim': w, 'ours': {'lines': g.get('lines'), 'cursor': g.get('cursor')}})
        if not k: print('   NOT KNOWN', json.dumps(c, ensure_ascii=False))
json.dump(res, open('seeds.json', 'w', errors='surrogateescape'), ensure_ascii=False, indent=0)
