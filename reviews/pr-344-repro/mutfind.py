# mutfind.py N SEED: cases where a driver with an uncaught plant answers differently from
# the PR's; then Neovim on those
import json, random, sys
sys.path.insert(0, '/home/claude/pr344/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
n, seed = int(sys.argv[1]), int(sys.argv[2])
src = open('/home/claude/r344/tabs.py').read().split('cases = [gen()')[0].split("n, seed = ")[0] + "\n" + "r = random.Random(seed)\n" + open('/home/claude/r344/tabs.py').read().split("r = random.Random(seed)\n")[1].split('cases = [gen()')[0]
exec(src)
MOVE += ['zfj', 'zc', 'zo', 'zfk', 'za']   # closed folds, for the plant in move.c
cases = [gen() for _ in range(n)] + [C.gen_case(r) for _ in range(n // 2)]
def run(d):
    with ThreadPoolExecutor(4) as x: return list(x.map(lambda c: C.ours(d, c), cases))
key = lambda g: (g.get('lines'), g.get('cursor'), 'error' in g)
pr = run('/home/claude/r344/drv-pr')
for m in (2, 3, 5, 6, 9):
    got = run('/home/claude/r344/drv-m%d' % m)
    d = [(c, p, g) for c, p, g in zip(cases, pr, got) if key(p) != key(g)]
    print('plant %d: %d of %d cases answer differently' % (m, len(d), len(cases)), flush=True)
    if d:
        d.sort(key=lambda x: len(x[0]['keys']))
        want = C.nvim([x[0] for x in d[:6]])
        for (c, p, g), w in zip(d, want):
            print('   %s %s | nvim %s | pr %s | plant %s' % (json.dumps(c['text'], ensure_ascii=False), ' '.join(c['keys']), 'same as pr' if C.same(p, w) else 'same as plant' if C.same(g, w) else 'neither', (p.get('lines'), p.get('cursor')), (g.get('lines'), g.get('cursor'))))
