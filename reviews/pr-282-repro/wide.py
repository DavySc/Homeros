import sys, json, random, os
from concurrent.futures import ThreadPoolExecutor
src = open('tools/conform.py').read().replace('\nmain()', '\n')
C = type(sys)('C'); C.__dict__['__file__'] = os.path.abspath('tools/conform.py'); exec(compile(src, 'conform', 'exec'), C.__dict__)
drv, n, seed, wrap = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4] == 'wrap'
C.CODES.update({'<C-e>': 5, '<C-y>': 25})
known = json.load(open('tests/conform-known.json'))
r = random.Random(seed)
W = ['<ScrollWheel%s:%%d,%%d>' % d for d in ('Up', 'Down', 'Left', 'Right')]
def cell(): return (r.randint(0, 23), r.randint(0, 79))
def gen():
    lines = []
    for _ in range(r.randint(1, 120)):
        lines.append(r.choice(['', '    ', '\t', '\t\t']) + ' '.join(r.choice(C.WORDS) for _ in range(r.choice([0, 3, 8, 30, 70]))))
    keys = r.choice([[], ['<C-w>s'], ['<C-w>v'], ['<C-w>s', '<C-w>v'], ['<C-w>v', '<C-w>s'], ['<C-w>s', '<C-w>s'], ['<C-w>v', '<C-w>v']])[:]
    if wrap: keys.append(':set wrap<CR>')
    for _ in range(r.randint(2, 10)):
        x = r.random()
        if x < .5:
            p = cell()
            for _ in range(r.randint(1, 8)):
                if r.random() < .3: p = cell()
                keys.append(r.choice(W) % p)
        elif x < .7: keys.append(r.choice(['j', 'k', 'G', 'gg', '$', '0', 'w', '5j', '9k', '<C-d>', '<C-u>', '<C-e>', '<C-y>', 'zt', 'zb', 'zz', 'L', 'H', 'M', '20|', '70|']))
        elif x < .8: keys.append('<C-w>w')
        elif x < .86: keys += ['i', r.choice(['x', '<CR>', 'ab']), W[r.randint(0, 3)] % cell(), r.choice(['y', '<BS>', '']), '<Esc>']
        elif x < .9: keys += [r.choice(['v', 'V']), W[r.randint(0, 3)] % cell(), W[r.randint(0, 3)] % cell(), r.choice(['d', 'y', '<Esc>', '>'])]
        elif x < .95: keys += [r.choice(['d', 'y', '>', 'gU']), W[r.randint(0, 3)] % cell()]
        else: keys.append(r.choice(['x', 'dd', 'u', 'J', 'dG', 'dgg', 'p']))
    return {'text': '\n'.join(lines) + '\n', 'keys': [k for k in keys if k]}
cases = [gen() for _ in range(n)]
want = C.nvim(cases)
with ThreadPoolExecutor(os.cpu_count()) as x: got = list(x.map(lambda c: C.ours(drv, c), cases))
out = []
kn = 0
for c, w, g in zip(cases, want, got):
    if C.same(g, w): continue
    if C.known_rule(known, c) and 'error' not in g: kn += 1; continue
    out.append({'case': c, 'nvim': {k: w.get(k) for k in ('cursor', 'view')}, 'ours': {k: g.get(k) for k in ('cursor', 'view', 'error', 'stderr')}, 'lines': g.get('lines') == w['lines']})
json.dump(out, open('/tmp/rv/wide-%d-%s.json' % (seed, sys.argv[4]), 'w'), ensure_ascii=False)
print(seed, sys.argv[4], len(cases), 'known', kn, 'differ', len(out), 'errors', sum('error' in d['ours'] and d['ours']['error'] is not None for d in out))
