# rules.py TREE BASEKNOWN SEEDS N: for each rule the PR widened, the random cases the new rule covers and the old
# did not; runs only those against Neovim and prints the ones that differ (what the wider rule excuses today)
import sys, json, random, re
from concurrent.futures import ThreadPoolExecutor
tree, basek, seeds, n = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
sys.path.insert(0, tree + '/tools')
import conform as c
new = json.load(open(tree + '/tests/conform-known.json')); old = json.load(open(basek))
oldby = {json.dumps(k['example'], sort_keys=True): k for k in old}
pairs = [(oldby[json.dumps(k['example'], sort_keys=True)], k) for k in new
         if json.dumps(k['example'], sort_keys=True) in oldby and (k['keys'], k.get('text')) != (oldby[json.dumps(k['example'], sort_keys=True)]['keys'], oldby[json.dumps(k['example'], sort_keys=True)].get('text'))]
print(len(pairs), 'rules changed')
cases = []
for seed in range(7001, 7001 + seeds):
    r = random.Random(seed)
    cases += [c.gen_case(r) for _ in range(n)]
    for i, (f, d) in enumerate([(c.gen_mouse, 5), (c.gen_macro, 5), (c.gen_code, 5), (c.gen_line, 10)], 1):
        rm = random.Random(seed * 7919 + i); cases += [f(rm) for _ in range(n // d)]
    rm = random.Random(seed * 7919 + 5); cases += [c.gen_case(rm, '.go') for _ in range(n // 10)]
print(len(cases), 'cases')
drv = tree + '/build/san/conform_drv'
res = {}
for i, (o, k) in enumerate(pairs):
    mo = [x for x in cases if c.known_rule([o], x)]; mn = [x for x in cases if c.known_rule([k], x)]
    only = [x for x in mn if not c.known_rule([o], x)]
    print('\nRULE %d: %s\n  old %s\n  new %s\n  old covers %d, new covers %d (%d more)' % (i, k['why'][:90], o['keys'], k['keys'], len(mo), len(mn), len(only)), flush=True)
    only = only[:400]
    want = c.nvim(only)
    with ThreadPoolExecutor(4) as x: got = list(x.map(lambda q: c.ours(drv, q), only))
    d = [(q, w, g) for q, w, g in zip(only, want, got) if 'crashed' not in w and not c.same(g, w)]
    alone = [t for t in d if not c.known_rule([z for z in new if z is not k], t[0])]
    print('  of %d run: %d differ, %d of them known by no other rule' % (len(only), len(d), len(alone)))
    res[i] = [dict(q, nvim=w, ours=g) for q, w, g in alone]
    for q, w, g in alone[:12]:
        print('  ', json.dumps({'text': q['text'], 'keys': q['keys'], **({'ext': q['ext']} if 'ext' in q else {})}, ensure_ascii=False)[:500])
        print('     nvim', str(w.get('lines'))[:200], w.get('cursor'), w.get('view')); print('     ours', str(g.get('lines'))[:200], g.get('cursor') or g, g.get('view'))
json.dump(res, open('rules-found.json', 'w'), ensure_ascii=False)
