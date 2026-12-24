#!/usr/bin/env python3
"""PR 197 review: N of conform.py's own mouse cases from a fresh seed, against nvim.
usage: fresh.py CONFORM_PY DRIVER N SEED [out.json]"""
import sys, json, random, os
src = open(sys.argv[1]).read()
g = {'__name__': 'conform', '__file__': sys.argv[1]}
exec(compile(src.rstrip()[:-len('main()')], sys.argv[1], 'exec'), g)
n, seed = int(sys.argv[3]), int(sys.argv[4])
r = random.Random(seed)
MOUSE, INS, WORDS, VOPS = g['MOUSE'], g['INS'], g['WORDS'], g['VOPS']
def gen_mine(r):
    # the review's own mix: long lines (the window scrolls sideways), gestures
    # in Insert mode with double clicks and drags, a drag with no release
    lines = []
    for _ in range(r.randint(1, 60)):
        lines.append(r.choice(['', '    ', '\t', '\t\t']) + ' '.join(r.choice(WORDS) for _ in range(r.choice([0, 3, 8, 8, 30, 45]))))
    split = r.choice(['s', 'v']) if r.random() < .3 else ''
    keys = ['<C-w>' + split] if split else []
    cell = g['cell']
    for _ in range(r.randint(1, 6)):
        x = r.random()
        if x < .35: g['gesture'](r, keys, split)
        elif x < .7:
            keys += [r.choice(['i', 'a', 'o', 'O', 'A', 'S', 'cc', 'R']), r.choice(INS)]
            for _ in range(r.randint(1, 3)):
                p = cell(r, split)
                for _ in range(r.choice([1, 1, 2, 2, 3, 4])): keys += [MOUSE[0] % p] + ([MOUSE[2] % p] if r.random() < .8 else [])
                if r.random() < .5:
                    if keys[-1].startswith('<LeftRelease'): keys.pop()
                    for _ in range(r.randint(1, 3)): p = cell(r); keys.append(MOUSE[1] % p)
                    if r.random() < .8: keys.append(MOUSE[2] % p)
                keys.append(r.choice(INS + ['<C-o>', 'd', 'y', 'c', 'o', '<Esc>']))
            keys += [r.choice(INS), '<Esc>']
        elif x < .85:
            keys += [r.choice(['$', '0', 'w', 'G', 'gg', 'zl', '20zl', 'zh', '40|', '120|'])]
        else:
            keys.append('<Esc>'); g['command'](r, keys, 1)
    return {'text': '\n'.join(lines) + '\n', 'keys': ['gg' if k == 'go' else k for k in keys]}
g['gen_mine'] = gen_mine
gen = g.get(os.environ.get('GEN', 'gen_mouse'))
cases = [gen(r) for _ in range(n)]
known = json.load(open(os.path.join(os.path.dirname(sys.argv[1]), '..', 'tests', 'conform-known.json')))
want = g['nvim'](cases)
bad = nk = 0; diffs = []
for c, w in zip(cases, want):
    o = g['ours'](sys.argv[2], c)
    if g['same'](o, w): continue
    if 'error' not in o and g['known_rule'](known, c): nk += 1; continue
    bad += 1; diffs.append(dict(c, nvim=w, ours=o))
print('%d mouse cases (seed %d): %d differ, %d more known' % (n, seed, bad, nk))
if len(sys.argv) > 5: json.dump(diffs, open(sys.argv[5], 'w'), ensure_ascii=False, indent=0)
for d in diffs[:3]: print(' ', json.dumps(d['keys']), '\n    nvim', d['nvim']['cursor'], 'ours', d['ours'].get('cursor') or d['ours'])
