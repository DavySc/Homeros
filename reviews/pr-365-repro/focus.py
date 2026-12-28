# focus.py TREE KIND N SEED: random cases aimed at one of the PR's fixes, against Neovim
import sys, json, random
from concurrent.futures import ThreadPoolExecutor
tree, kind, n, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
sys.path.insert(0, tree + '/tools')
import conform as c
r = random.Random(seed)
W = ['a', 'bc', 'def', '\t', '  ', 'é', '日本', 'x̀́', '', 'ghij', '-3', '(', '👩‍💻']
def text(lo=2, hi=6):
    return '\n'.join(r.choice(['', '  ', '\t', '    ']) + ' '.join(r.choice(W) for _ in range(r.randint(0, 5))) for _ in range(r.randint(lo, hi))) + '\n'
MOVE = ['j', 'k', 'l', 'h', '$', '0', 'w', 'e', 'gg', 'G', '^', '2l', '3l', '2j']
def blockput():   # a block cut or yanked (often past short lines), put back, then a key that shows the cursor's cell
    k = [r.choice(MOVE) for _ in range(r.randint(0, 3))] + ['<C-v>'] + [r.choice(MOVE) for _ in range(r.randint(0, 3))]
    if r.random() < .2: k += ['"', 'a']
    k.append(r.choice(['y', 'd', 'Y', 'D', 'x', 'c<Esc>']))
    for _ in range(r.randint(1, 3)):
        k += [r.choice(MOVE) for _ in range(r.randint(0, 3))]
        if r.random() < .3: k += [r.choice(['<C-v>', 'v', 'V'])] + [r.choice(MOVE) for _ in range(r.randint(0, 2))]
        if r.random() < .15: k += ['"', r.choice(['a', 'b', '_', '-', '0'])]
        if r.random() < .3: k.append(r.choice(['2', '3']))
        k.append(r.choice(['p', 'P', 'gp', 'gP', 'p', 'P', ']p', '[p']))
        k += r.choice([[], ['ix<Esc>'], ['ax<Esc>'], ['j', 'x'], ['k', 'x'], ['`]', 'x'], ['`[', 'x'], ['<C-v>', 'd'], ['<C-v>', '$', 'A', 'z', '<Esc>'], ['u'], ['.'], ['gv', 'd'], ['l', 'x'], ['h', 'x'], ['r', 'q']])
    return {'text': text(), 'keys': k}
def lineput():    # whole lines put over a selection, marks on that line and around
    k = []
    for m in 'abc':
        k += [r.choice(MOVE) for _ in range(r.randint(0, 2))] + ['m', m]
    k += [r.choice(MOVE) for _ in range(r.randint(0, 2))] + [r.choice(['yy', 'yj', 'dd', 'Y'])]
    k += [r.choice(MOVE) for _ in range(r.randint(0, 3))] + [r.choice(['v', 'v', '<C-v>', 'V'])] + [r.choice(MOVE) for _ in range(r.randint(0, 2))]
    if r.random() < .2: k.append(r.choice(['2', '3']))
    k.append(r.choice(['p', 'P', 'p', 'gp', 'gP']))
    k += r.choice([['`', 'a', 'x'], ['`', 'b', 'x'], ['`', 'c', 'x'], ["'", 'a', 'x'], ['`', '<', 'x'], ['`', '>', 'x'], ['`', '[', 'x'], ['`', ']', 'x'], ['u', '`', 'a', 'x'], ['gv', 'd'], ['`', 'a', 'x', '`', 'b', 'x', '`', 'c', 'x']])
    return {'text': text(), 'keys': k}
INS = ['<C-d>', '<C-t>', '<C-d>', 'x', '<CR>', '<PageDown>', '<PageUp>', '<BS>', '<Up>', '<Down>', '0<C-d>', '^<C-d>', '<C-o>G', '<C-o>gg']
def insdent():    # Ctrl-D and Ctrl-T in Insert mode after the view moved; a wheel key at the end so the views are compared
    k = ['<C-w>' + r.choice('sv')] if r.random() < .3 else []
    k += r.choice([[], ['>>'], ['3>>'], ['G'], ['<PageDown>'], ['<C-w>w'], ['10j'], ['30j', 'zt'] ])
    k.append(r.choice(['i', 'A', 'o', 'O', 'I', 'cc']))
    k += [r.choice(INS) for _ in range(r.randint(1, 6))]
    if r.random() < .5: k.append('<Esc>')
    k.append('<ScrollWheelLeft:0,0>')
    return {'text': ''.join(r.choice(['', '    ', '\t', '\t\t', '        ']) + 'l%d %s\n' % (i, r.choice(W)) for i in range(r.randint(2, 80))), 'keys': k}
M = c.MOUSE
def drag():       # a double (or triple, fourth) click, then drags below and above the window, then an operator
    lines = [r.choice(['', '    ', '\t']) + ' '.join(r.choice(c.WORDS) for _ in range(r.randint(0, 8))) for _ in range(r.randint(1, 70))]
    for _ in range(r.randint(0, 3)): lines.insert(r.randint(0, len(lines)), ' '.join(r.choice(c.WORDS) for _ in range(r.randint(20, 60))))
    k = r.choice([[], [], ['<PageDown>'], ['G'], ['<C-w>s'], ['20j']])
    p = (r.randint(0, 21), r.randint(0, 40))
    for _ in range(r.randint(1, 3)): k += [M[0] % p, M[2] % p]
    k.append(M[0] % p)
    for _ in range(r.randint(1, 5)):
        p = (r.choice([22, 23, 22, 23, 21, 0, r.randint(0, 23)]), r.randint(0, 79))
        k.append(M[1] % p)
    if r.random() < .8: k.append(M[2] % p)
    k.append(r.choice(['d', 'y', '>', 'gU', '<Esc>', 'ox', '<Esc>ix', 'c', '$', 'A', 'J', '~']))
    return {'text': '\n'.join(lines) + '\n', 'keys': k}
def dragup():     # the lower of two windows: a double click, then drags above its first row (and below its last)
    lines = [r.choice(['', '    ', '\t']) + ' '.join(r.choice(c.WORDS) for _ in range(r.randint(0, 8))) for _ in range(r.randint(20, 70))]
    for _ in range(r.randint(0, 3)): lines.insert(r.randint(0, len(lines)), ' '.join(r.choice(c.WORDS) for _ in range(r.randint(20, 60))))
    k = ['<C-w>s'] + r.choice([['G'], ['<PageDown>', '<PageDown>'], ['30j'], ['G', '<PageUp>']])
    p = (r.randint(12, 21), r.randint(0, 40))
    k += [M[0] % p, M[2] % p] * r.randint(1, 3) + [M[0] % p]
    for _ in range(r.randint(1, 5)):
        p = (r.choice([0, 3, 8, 10, 0, 22, 23, r.randint(0, 23)]), r.randint(0, 79))
        k.append(M[1] % p)
    if r.random() < .8: k.append(M[2] % p)
    k.append(r.choice(['d', 'y', '>', 'gU', '<Esc>', 'ox', '<Esc>ix', 'c', '$', 'A', 'J', '~']))
    return {'text': '\n'.join(lines) + '\n', 'keys': k}
def blockh():      # a Visual block leaves the cursor inside a Tab or past a line's end; then h and its kin, then a key that shows the cell
    k = [r.choice(MOVE) for _ in range(r.randint(0, 3))] + ['<C-v>'] + [r.choice(MOVE) for _ in range(r.randint(0, 3))]
    k.append(r.choice(['y', 'Y', 'd', '<Esc>', 'y', '$y', 'o<Esc>', 'O<Esc>', 'I<Esc>', 'A<Esc>', '>', 'J']))
    for _ in range(r.randint(1, 3)):
        k.append(r.choice(['h', 'h', '2h', '<BS>', '<Left>', 'l', 'X', 'dh', 'yh', 'i<Left><Esc>', 'b', 'ge', 'j', 'k']))
    k += r.choice([['P'], ['p'], ['gP'], ['x'], ['ix<Esc>'], ['ax<Esc>'], ['r', 'q'], ['<C-v>', 'd'], ['<C-v>', 'j', 'I', 'z', '<Esc>'], ['~'], ['D'], ['v', 'd']])
    return {'text': text(), 'keys': k}
def wide():        # block puts and h after a block, on lines that often end in a double-width character
    global W
    keep, W = W, ['好', '日本', 'a好', '👩‍💻', 'ab', 'c', '\t', 'é', '好\t', 'x̀́', '', 'xyz好']
    q = r.choice([blockput, blockh])()
    W = keep
    return q
cases = [globals()[kind]() for _ in range(n)]
known = json.load(open(tree + '/tests/conform-known.json'))
want = c.nvim(cases)
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda q: c.ours(tree + '/build/san/conform_drv', q), cases))
bad = []; nk = 0
for q, w, g in zip(cases, want, got):
    if 'crashed' in w or c.same(g, w): continue
    if 'error' not in g and c.known_rule(known, q): nk += 1; continue
    bad.append(dict(q, nvim=w, ours=g))
json.dump(bad, open('focus-%s-%d.json' % (kind, seed), 'w'))
print('%s seed %d: %d cases, %d differ, %d more known' % (kind, seed, n, len(bad), nk))
for q in bad[:8]:
    print(' ', json.dumps({'text': q['text'], 'keys': q['keys']}, ensure_ascii=False)[:300]); print('    nvim', str(q['nvim'].get('lines'))[:150], q['nvim'].get('cursor'), q['nvim'].get('view')); print('    ours', str(q['ours'].get('lines'))[:150], q['ours'].get('cursor') or q['ours'], q['ours'].get('view'))
