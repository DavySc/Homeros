# tabs.py N SEED: random Tab-heavy cases with |, Visual starts, block edits and joins;
# Neovim against the PR and its base
import json, random, sys
sys.path.insert(0, '/home/claude/pr346/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
n, seed = int(sys.argv[1]), int(sys.argv[2])
r = random.Random(seed)
W = ['\t', '\t', '\t\t', ' ', '  ', 'a', 'foo', 'é', '𐐀x', 'x\u0301', '-', '(b)', '', '💻', '好', '日本', '\t好', '\t💻', '∀', '\x01', 'λ']
MOVE = ['h', 'j', 'k', 'l', '0', '^', '$', 'w', 'b', 'e', 'gg', 'G', '|', '|', '|', '_', '+', '-', 'g_', '<Home>', '<End>', ' ', '<BS>', '{', '}', '[]', ';', 'f\t', 't\t', 'F\t']
VIS = ['v', 'V', '<C-v>', '<C-v>', 'gv']
VOP = ['d', 'c', 'y', '<', '>', '~', 'J', 'gJ', 'I', 'A', 'p', 'x', 'r', 'o', 'O', '$', '<Esc>', '<Esc>', 'u', 'U', 'D', 'C', 'S', 'Y', 's', 'X']
NOP = ['x', 'X', 'J', 'gJ', 'p', 'P', 'u', '<C-r>', '.', '>>', '<<', 'dd', 'D', 'i', 'a', 'A', 'I', 'R', 'o', '<Del>', '~', 'yy', 'cc', 's']
INS = ['q', 'z', '好', '💻', '<Tab>', '<Right>', '<Left>', '<Del>', '<BS>', '<CR>', '<Up>', '<Down>', '<End>', '<Home>', 'é']
def cnt(): return r.choice(['', '', '2', '3', '4', '5', '6', '8', '9', '12', '17'])
def gen():
    text = '\n'.join(''.join(r.choice(W) for _ in range(r.randint(0, 5))) for _ in range(r.randint(1, 4))) + '\n'
    keys, mode = [], 'n'
    t = r.random()
    if t < .35:    # the PR's first change: a column inside a Tab, then Visual
        keys += r.sample(MOVE, r.randint(0, 2)) + [str(r.randint(1, 20)), '|'] * r.randint(1, 2) + ([r.choice(['v', 'V', '<C-v>', '<C-v>'])] if r.random() < .8 else [])
        mode = 'v' if keys[-1] in ('v', 'V', '<C-v>') else 'n'
    elif t < .5:
        keys += [r.choice(['$', 'gg', 'G', 'go', '<End>']), r.choice(['v', 'V', '<C-v>', '<C-v>'])]; mode = 'v'
    elif t < .8:   # the second: a block's c, Right past the end, a Delete that joins
        keys += r.sample(MOVE, r.randint(0, 2)) + ['<C-v>'] + r.sample(MOVE, r.randint(0, 2)) + [r.choice(['c', 'c', 's', 'A', 'I', 'C', '$A'])] + [r.choice(INS + ['<Right>', '<Right>', '<Del>', '<Del>', '<End>']) for _ in range(r.randint(1, 5))] + ['<Del>', r.choice('qz')]
        mode = 'i'
    for _ in range(r.randint(3, 14)):
        if mode == 'i':
            if r.random() < .35: keys.append('<Esc>'); mode = 'n'
            else: keys.append(r.choice(INS))
            continue
        x = r.random()
        if x < .45:
            c = cnt()
            if c: keys.append(c)
            keys.append(r.choice(MOVE))
        elif x < .65 and mode == 'n': keys.append(r.choice(VIS)); mode = 'v'
        elif mode == 'v':
            k = r.choice(VOP); keys.append(k)
            if k == 'r': keys.append(r.choice('x,'))
            if k in ('c', 'I', 'A', 'C', 'S', 's'): mode = 'i'
            elif k not in ('o', 'O', '$'): mode = 'n'
        else:
            k = r.choice(NOP); keys.append(k)
            if k in ('i', 'a', 'A', 'I', 'R', 'o', 'cc', 's'): mode = 'i'
    if mode != 'n': keys.append('<Esc>')
    keys += ['i', '#', '<Esc>'] if r.random() < .5 else []
    return {'text': text, 'keys': keys}
cases = [gen() for _ in range(n)]
known = json.load(open('/home/claude/pr346/tests/conform-known.json'))
want = C.nvim(cases)
def run(d):
    with ThreadPoolExecutor(3) as x: return list(x.map(lambda c: C.ours(d, c), cases))
pr, base = run('/home/claude/r346/drv-pr346'), run('/home/claude/r346/drv-pr344')
st = {'fixed': [], 'broken': [], 'both': [], 'err': []}
ok = 0
for c, w, p, b in zip(cases, want, pr, base):
    if 'crashed' in w: continue
    if 'error' in p: st['err'].append((c, w, p, b)); continue
    sp, sb = C.same(p, w), C.same(b, w)
    if sp and sb: ok += 1
    elif sp: st['fixed'].append((c, w, p, b))
    elif sb: st['broken'].append((c, w, p, b))
    else: st['both'].append((c, w, p, b))
print('seed %d: %d cases, %d same on both, %d fixed by the PR, %d broken by the PR, %d differ on both, %d driver errors' % (seed, n, ok, len(st['fixed']), len(st['broken']), len(st['both']), len(st['err'])))
kb = [x for x in st['both'] if C.known_rule(known, x[0])]
print('  of those on both: %d match a known entry; of the broken: %d' % (len(kb), sum(1 for x in st['broken'] if C.known_rule(known, x[0]))))
json.dump({k: [{'case': c, 'nvim': w, 'pr': {'lines': p.get('lines'), 'cursor': p.get('cursor'), 'error': str(p.get('error', '')), 'stderr': p.get('stderr', '')[-600:]}, 'base': {'lines': b.get('lines'), 'cursor': b.get('cursor')}, 'known': bool(C.known_rule(known, c))} for c, w, p, b in v] for k, v in st.items()}, open('wide-%d.json' % seed, 'w', errors='surrogateescape'), ensure_ascii=False, indent=1)
