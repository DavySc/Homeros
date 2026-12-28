# widened.py TREE BASEKNOWN N SEED...: random cases as `make conform` makes them; prints each case
# that differs from Neovim and is known by the tree's list but not by the base's (what the wider rules hide),
# and each that no rule knows
import sys, os, json, random
from concurrent.futures import ThreadPoolExecutor
tree, basek, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
sys.path.insert(0, tree + '/tools')
import conform as c
new = json.load(open(tree + '/tests/conform-known.json')); old = json.load(open(basek))
drv = tree + '/build/san/conform_drv'
for seed in map(int, sys.argv[4:]):
    r = random.Random(seed)
    cases = [c.gen_case(r) for _ in range(n)]
    for i, (f, d) in enumerate([(c.gen_mouse, 5), (c.gen_macro, 5), (c.gen_code, 5), (c.gen_line, 10)], 1):
        rm = random.Random(seed * 7919 + i); cases += [f(rm) for _ in range(n // d)]
    rm = random.Random(seed * 7919 + 5); cases += [c.gen_case(rm, '.go') for _ in range(n // 10)]
    want = c.nvim(cases)
    with ThreadPoolExecutor(4) as x: got = list(x.map(lambda k: c.ours(drv, k), cases))
    nk = nw = nb = 0; out = []
    for k, w, g in zip(cases, want, got):
        if 'crashed' in w or c.same(g, w): continue
        kn, ko = c.known_rule(new, k), c.known_rule(old, k)
        if 'error' in g or not kn: nb += 1; tag = 'UNKNOWN'
        elif not ko: nw += 1; tag = 'WIDENED ' + kn['why'][:40]
        else: nk += 1; continue
        out.append(dict(k, tag=tag)); print(tag, json.dumps({'text': k['text'], 'keys': k['keys'], **({'ext': k['ext']} if 'ext' in k else {})}, ensure_ascii=False))
        print('   nvim', w.get('lines'), w.get('cursor'), w.get('view')); print('   ours', g.get('lines'), g.get('cursor') or g, g.get('view'))
    json.dump(out, open('found-%d.json' % seed, 'w'), ensure_ascii=False)
    print('seed %d: %d cases, %d unknown, %d known only by the wider rules, %d known by the base list too' % (seed, len(cases), nb, nw, nk), flush=True)
