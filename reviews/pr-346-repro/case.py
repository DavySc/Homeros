# case.py N SEED: random changes of case over accented letters, edits between, then g; and g,
# Neovim against the second head (drv-p2) and the first (drv-pr346)
import json, random, sys
sys.path.insert(0, '/home/claude/pr346/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
n, seed = int(sys.argv[1]), int(sys.argv[2])
r = random.Random(seed)
W = ['foo', 'é', 'Éa', 'λx', 'x', 'ab', '  ', 'bar baz', 'Ω', '']
MOVE = ['h', 'j', 'k', 'l', '0', '$', 'w', 'b', 'gg', 'G', '^']
EDIT = ['x', 'rz', 'dd', 'ix<Esc>', 'J', 'u', '<C-r>', 'p', 'yy']
CASE = ['g~', 'gU', 'gu']
MOT = ['j', '2j', 'k', 'w', '$', 'G', 'gg', 'l', 'iw', 'ip', '~']
def keys_of(s):
    out, i = [], 0
    while i < len(s):
        if s[i] == '<': j = s.index('>', i); out.append(s[i:j + 1]); i = j + 1
        else: out.append(s[i]); i += 1
    return out
def gen():
    text = '\n'.join(' '.join(r.choice(W) for _ in range(r.randint(0, 4))) for _ in range(r.randint(2, 5))) + '\n'
    k = []
    for _ in range(r.randint(3, 9)):
        x = r.random()
        if x < .3: k += keys_of(r.choice(MOVE))
        elif x < .5: k += keys_of(r.choice(EDIT))
        elif x < .8:
            op = r.choice(CASE); m = r.choice(MOT)
            k += [op] + (keys_of(op) if m == '~' and False else keys_of(m if m != '~' else op[1]))
        elif x < .9: k += [r.choice(['', '2', '3', '5']) or '1', '~']
        else: k += [r.choice(['v', 'V', '<C-v>'])] + keys_of(r.choice(MOVE)) + [r.choice(['~', 'U', 'u'])]
    for _ in range(r.randint(1, 4)):
        c = r.choice(['', '', '2', '3'])
        k += ([c] if c else []) + [r.choice(['g;', 'g;', 'g;', 'g,', '`.', "'."])]
    k += ['r', '#']
    return {'text': text, 'keys': k}
cases = [gen() for _ in range(n)]
known = json.load(open('/home/claude/pr346/tests/conform-known.json'))
want = C.nvim(cases)
def run(d):
    with ThreadPoolExecutor(3) as x: return list(x.map(lambda c: C.ours(d, c), cases))
pr, base = run('/home/claude/r346/drv-p2'), run('/home/claude/r346/drv-pr346')
st = {'fixed': [], 'broken': [], 'both': []}
ok = 0
for c, w, p, b in zip(cases, want, pr, base):
    if 'crashed' in w: continue
    sp, sb = C.same(p, w) and 'error' not in p, C.same(b, w)
    if sp and sb: ok += 1
    else: st['fixed' if sp else 'broken' if sb else 'both'].append({'case': c, 'nvim': w, 'pr': {'lines': p.get('lines'), 'cursor': p.get('cursor'), 'error': str(p.get('error', ''))}, 'base': {'lines': b.get('lines'), 'cursor': b.get('cursor')}, 'known': bool(C.known_rule(known, c))})
print('seed %d: %d cases, %d same on both, %d fixed by the second head, %d broken, %d differ on both (%d known)' % (seed, n, ok, len(st['fixed']), len(st['broken']), len(st['both']), sum(x['known'] for x in st['both'])))
json.dump(st, open('case-%d.json' % seed, 'w'), indent=1)
