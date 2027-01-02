# rnd2.py SEED N DRVA DRVB: random inserts at cursors WITHOUT the mouse; prints the cases where the two drivers differ
import sys, re, os, random, json
sys.path.insert(0, '/home/claude/Homeros/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
seed, n, da, db = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3], sys.argv[4]
R = random.Random(seed)
TEXTS = ['ab cd ef gh\nab cd ef gh\nij kl mn\n', '\tab cd\n\tef gh\n\tij kl\n', 'a b c\nd e f\ng h i\n', 'ab cd\n\nef\n' + 'line x\n' * 40]
CUR = ['QjQj', 'QwQw', 'QjQ', 'QjQjk', 'QwQjQ', 'QjQwQj']
INS = ['i', 'a', 'A', 'I', 'o', 'O', 'vc', 'vs', 'Vc', 'cw', 'C', 'S', 'R', '3i', 'vjc', '<C-v>jI', '<C-v>jA', 'ciw', 'vec', 's', 'i<C-o>v', '"ayiw@a', 'qaiX<Esc>q@a', 'vA', 'cc', 'v', 'V', '<C-v>', 'vj', 've']
K = ['X', 'XY', 'xy z', '<BS>', '<C-w>', '<C-u>', 'X<CR>', '<Tab>', '<C-t>', '<C-d>', '<C-v><C-e>', '<C-v><C-u>', '<C-e>', '<C-y>', '<C-b>', '<C-f>', '<Left>', '<Right>', '<Home>', '<End>', '<PageDown>', '<PageUp>', '<C-o>', '<C-r>a', '<Esc>', '<Esc>', 'd', '~', 'c', 'rZ', 'U', 'o', 'x', 'J', '.', 'u', 'gv', 'v', 'j', 'w', 'f ', 'iZ', 'A', '"ay', '@a', 'p']
def case():
    k = R.choice(CUR) + R.choice(INS)
    for _ in range(R.randrange(1, 7)): k += R.choice(K)
    return {'text': R.choice(TEXTS), 'keys': re.findall('<[^<>]+>|.', k + '<Esc>'), 'mc': 1}
cs = [case() for _ in range(n)]
def one(c): return C.ours(da, c), C.ours(db, c)
with ThreadPoolExecutor(2) as x: rs = list(x.map(one, cs))
bad = 0
for c, (a, b) in zip(cs, rs):
    if a != b:
        bad += 1
        print('%s | %s' % (json.dumps(c['text'], ensure_ascii=False)[1:-1], ''.join(c['keys'])))
print('# seed %d: %d cases, %d differ' % (seed, n, bad))
