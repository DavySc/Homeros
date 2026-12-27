#!/usr/bin/env python3
"""fixes.py CONFORM N SEED DRIVER [MAIN_DRIVER]: random cases aimed at PR 349's
five fixes (failed f/t then an operator with the wheel sideways; the wheel
sideways then keys that read the cursor's column; Insert mode and the wheel
over another window; c at a line's end; a click into a window the wheel
scrolled while not current), in Neovim and in the driver(s).  Differences no
known rule matches are printed and written to $OUT."""
import sys, json, os, random
from concurrent.futures import ThreadPoolExecutor
def load(p):
    src = open(p).read(); g = {'__name__': 'c'}
    exec(compile(src.rstrip()[:-len('main()')], p, 'exec'), g); return g
C = load(sys.argv[1]); n, seed, drvs = int(sys.argv[2]), int(sys.argv[3]), sys.argv[4:]
W, INS, CH = C['WORDS'], C['INS'], C['CHARS']
WH = lambda d, p: '<ScrollWheel%s:%d,%d>' % ((d,) + p)
CL = lambda p: ['<LeftMouse:%d,%d>' % p, '<LeftRelease:%d,%d>' % p]
def cell(r, split):
    while True:
        p = (r.choice([0, 3, 9, 11, 15, 21, r.randint(0, 21)]), r.choice([0, 5, 38, 40, 79, r.randint(0, 79)]))
        if not (p[0] >= 22 or ('s' in split and p[0] in (10, 5, 16)) or ('v' in split and p[1] in (39, 19, 59))): return p
def gen(r):
    lines = []
    for _ in range(r.randint(1, 50)):
        lines.append(r.choice(['', '    ', '\t', '\t\t', '        ']) + ' '.join(r.choice(W + ['\t']) for _ in range(r.randint(0, 8))))
    for _ in range(r.randint(1, 4)):
        lines.insert(r.randint(0, len(lines)), r.choice(['', '\t']) + ' '.join(r.choice(W + ['\t']) for _ in range(r.randint(20, 60))))
    split = r.choice(['', '', 's', 'v', 's', 'v', 'ss', 'sv', 'vs'])
    keys = ['<C-w>' + s for s in split]
    if split and r.random() < .4: keys.append('<C-w>' + r.choice('wWtbp'))
    side = lambda: r.choice(['Left', 'Right', 'Right', 'Right'])
    anyw = lambda: r.choice(['Left', 'Right', 'Right', 'Up', 'Down', 'Down'])
    for _ in range(r.randint(2, 7)):
        a = r.choice('AABCCCDDEEM')
        if a == 'A':   # a failed (or not) f/t, then an operator whose motion sets no inclusive
            if r.random() < .7: keys.append(r.choice(['d', 'y', 'c', 'gU', 'v', '']))
            keys += r.choice([[r.choice('fFtT'), r.choice(CH + ['Z', 'Z', '<Up>', '<Tab>'])], [';'], [',']])
            if keys[-2:-1] == ['c'] or (len(keys) > 2 and keys[-3] == 'c'): keys += ['q', '<Esc>']
            if r.random() < .3: keys.append('<Esc>')
            keys.append(r.choice(['d', 'd', 'y', 'c', 'gU', 'g~']))
            keys += r.choice([[WH(side(), cell(r, split))], [WH(side(), cell(r, split))], CL(cell(r, split)), ['l'], ['<Esc>']])
            if keys[-1].startswith('<Scroll') and r.random() < .3: keys.append(r.choice(['l', 'w', '$']))
            keys += ['z', '<Esc>']
        elif a == 'B':   # the wheel sideways, then a key that reads the cached column
            keys.append(r.choice(['v', '<C-v>', 'V', '', '', 'i<C-o>'.replace('<C-o>', '')]))
            if keys[-1] == 'i': keys.pop(); keys += ['i', '<C-o>']
            if keys[-1] == '': keys.pop()
            keys += r.choice([['$'], ['j'], ['f', '\t'], ['w'], [], ['|'], ['2', '0', '|']])
            for _ in range(r.randint(1, 3)): keys.append(WH(side(), cell(r, split)))
            keys += r.choice([['<Esc>', 'j'], ['<Esc>', 'k'], ['j'], ['k'], ['<Esc>', 'x'], ['o', '<Esc>', 'j'], ['<Esc>', 'gv', 'd'], ['I', 'x', '<Esc>'], ['A', 'x', '<Esc>'], ['$', 'd'], ['<Esc>', 'i', '<Down>', 'x', '<Esc>'], ['<Esc>', '<C-d>', 'j'], ['<Esc>', 'p']])
            keys.append('<Esc>')
        elif a == 'C':   # Insert mode and the wheel, over this window or another
            keys += [r.choice(['i', 'a', 'o', 'O', 'A', 'I', 'cc', 'S', 'R'])]
            for _ in range(r.randint(0, 2)): keys.append(r.choice(INS))
            for _ in range(r.randint(1, 3)):
                p = cell(r, split)
                for _ in range(r.randint(1, 3)): keys.append(WH(anyw(), p))
                if r.random() < .5: keys.append(r.choice(INS + ['<C-o>']))
                if keys[-1] == '<C-o>': keys.append(r.choice(['j', 'k', '$', '0', 'x', 'u']))
            keys.append('<Esc>')
            keys += r.choice([[], ['.'], ['u'], ['`', '['], ['`', ']'], ['j', '.'], ['u', '<C-r>']])
        elif a == 'D':   # c (and d, s) at a line's end, the view scrolled
            if r.random() < .5: keys += r.choice([['$'], ['$', 'h'], ['g', '_'], ['A', '<Esc>'], ['$', WH('Right', cell(r, split))], CL((r.randint(0, 21), 79)) if not split else ['$']])
            if r.random() < .3: keys += ['i', '<C-o>']
            keys += r.choice([['c', 'l'], ['c', '$'], ['C'], ['s'], ['c', 'e'], ['c', 'w'], ['d', 'l'], ['d', '$'], ['v', '$', 'c'], ['v', 'c'], ['c', 'h'], ['x'], ['c', WH('Right', cell(r, split))], ['c', 'f', r.choice(CH)], ['c', 't', 'Z'], ['2', 'c', 'l'], ['c', ' '], ['r', 'x'], ['<C-v>', '$', 'c'], ['c', 'i', 'w']])
            if keys[-1] in ('l', '$', 'C', 's', 'e', 'w', 'c', 'h', ' ') or keys[-2:-1] == ['c'] or keys[-3:-2] == ['c']: keys += [r.choice(['', 'x', '<BS>', '<CR>'])]
            if keys[-1] == '': keys.pop()
            keys.append('<Esc>')
            if r.random() < .3: keys.append(r.choice(['.', 'u', 'j', 'k']))
        elif a == 'E':   # the wheel over a window, a click (or CTRL-W) into one, j or k
            for _ in range(r.randint(1, 3)): keys.append(WH(side() if r.random() < .8 else anyw(), cell(r, split)))
            if r.random() < .2: keys.append('<Esc>')
            keys += r.choice([CL(cell(r, split)), CL(cell(r, split)), CL((cell(r, split)[0], 79)), ['<C-w>', 'w'], ['<C-w>', 'p'], []])
            if r.random() < .3: keys.append(WH(side(), cell(r, split)))
            keys += r.choice([['j'], ['k'], ['j', 'j'], ['<C-d>'], ['i', '<Down>', '<Esc>'], ['v', 'j', '<Esc>'], ['<C-w>', 'w', 'j'], ['<C-w>', 'p', 'k'], ['d', 'j'], ['$', 'j']])
        else:
            keys += r.choice([['j'], ['k'], ['w'], ['G'], ['gg'], ['<C-d>'], ['x'], ['u'], ['.'], ['$'], ['0'], ['<C-w>', 'w'], ['1', '0', 'l']])
    keys.append('<Esc>')
    if not any('ScrollWheel' in k for k in keys): keys.append(WH('Down', (0, 0)))   # so the views are compared
    return {'text': '\n'.join(lines) + '\n', 'keys': keys}
r = random.Random(seed)
cases = [gen(r) for _ in range(n)]
kn = json.load(open(os.path.join(os.path.dirname(sys.argv[1]), '..', 'tests', 'conform-known.json')))
with ThreadPoolExecutor(4) as x:
    want = list(x.map(lambda c: C['nvim1']([dict(c, feed=C['mouse_feed'](c['keys']))])[0], cases))
    got = [list(x.map(lambda c: C['ours'](d, c), cases)) for d in drvs]
out = open(os.environ.get('OUT', '/dev/null'), 'a', errors='surrogateescape')
for i, d in enumerate(drvs):
    bad = known = err = noans = 0
    for j, (c, w) in enumerate(zip(cases, want)):
        g = got[i][j]
        if 'crashed' in w: noans += 1; continue
        if 'error' in g: err += 1; print('DRIVER ERROR', d, json.dumps(c, ensure_ascii=False), g)
        if C['same'](g, w): continue
        if 'error' not in g and C['known_rule'](kn, c): known += 1; continue
        bad += 1
        if i == 0: out.write(json.dumps(dict(seed=seed, case=c, nvim=w, ours=g, main_same=(C['same'](got[1][j], w) if len(drvs) > 1 else None)), ensure_ascii=False) + '\n')
    print('%s: %d cases seed %d: %d differ, %d known, %d driver errors, %d no answer from Neovim' % (d, n, seed, bad, known, err, noans), flush=True)
