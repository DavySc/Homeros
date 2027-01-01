# rnd.py SEED N DRV: random inserts at cursors with drags, clicks, double clicks, the wheel and scroll keys, then commands; prints every case the driver ends with an error on (timeout, sanitizer)
import sys, re, os, random, json
sys.path.insert(0, '/home/claude/Homeros/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
seed, n, drv = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
R = random.Random(seed)
TEXTS = ['ab cd ef gh\nab cd ef gh\nij kl mn\n', 'ab\ncd\nef\n', '  ab\n  cd\n  ef\n\nxy\n', 'a b c\nd e f\ng h i\n' , '\tab cd\n\nef\n' + 'line\n' * 40, 'é ü ab\n日本 cd\nef\n']
CUR = ['QjQj', 'QwQw', 'QjQ', 'QjQjk', 'QwQjQ', 'GQkQk', 'QjQwQj', 'Q']
INS = ['i', 'a', 'A', 'I', 'o', 'O', 'vc', 'vs', 'Vc', 'cw', 'C', 'S', 'R', '3i', 'vjc', '<C-v>jI', '<C-v>jA', 'ciw', 'vec', 's', 'gi', 'i<C-o>v', '"ayiw@a', 'qaiX<Esc>q@a', 'vA', 'cc']
TYPED = ['X', 'XY', 'xy z', '<BS>', '<C-w>', '<C-u>', 'X<CR>', '<Tab>', '<C-t>', '<C-d>', '<C-v><C-e>', '<Left>', '<Right>', '<Home>', '<End>', '<Up>', '<Down>', '<PageDown>', '<PageUp>', '', '<C-o>', '<C-r>a']
def m():
    r, c, r2, c2 = R.randrange(0, 5), R.randrange(2, 18), R.randrange(0, 5), R.randrange(2, 18)
    k = R.randrange(7)
    if k == 0: return '<LeftMouse:%d,%d><LeftRelease:%d,%d>' % (r, c, r, c)
    if k == 1: return '<LeftMouse:%d,%d><LeftRelease:%d,%d>' % (r, c, r, c) * 2
    if k == 2: return '<LeftMouse:%d,%d><LeftRelease:%d,%d>' % (r, c, r, c) * 3
    if k == 3: return R.choice(['<ScrollWheelDown:%d,%d>', '<ScrollWheelUp:%d,%d>']) % (r, c)
    return '<LeftMouse:%d,%d><LeftDrag:%d,%d><LeftRelease:%d,%d>' % (r, c, r2, c2, r2, c2)
AFT = ['<Esc>', '<Esc><Esc>', 'd', '~', 'c', 'rZ', 'U', 'y', 'o', 'x', 'J', '>', 'Q', 'p', 'u', '<C-r>', '.', 'gv', 'v', 'V', '<C-v>', '<C-d>', '<C-u>', '<C-e>', '<C-y>', '<C-f>', '<C-b>', 'j', 'w', 'iZ', 'A', 'I', '<C-c>', '<C-g>', 'zqw', ':s/a/b/<CR>', 'P', '"ay', '@a', '<C-o>']
def case():
    k = R.choice(CUR) + R.choice(INS)
    for _ in range(R.randrange(0, 3)): k += R.choice(TYPED)
    for _ in range(R.randrange(1, 3)):
        k += m()
        for _ in range(R.randrange(0, 3)): k += R.choice(TYPED + AFT)
    for _ in range(R.randrange(1, 5)): k += R.choice(AFT + [m()])
    return {'text': R.choice(TEXTS), 'keys': re.findall('<[^<>]+>|.', k), 'mc': 1}
cs = [case() for _ in range(n)]
def one(c):
    try: return C.ours(drv, c)
    except Exception as e: return {'error': repr(e)[:100]}
with ThreadPoolExecutor(3) as x: rs = list(x.map(one, cs))
bad = 0
for c, r in zip(cs, rs):
    if 'error' in r:
        bad += 1
        print('%s | %s    # %s %s' % (json.dumps(c['text'], ensure_ascii=False)[1:-1], ''.join(c['keys']), r['error'], (r.get('stderr') or b'')[-160:] if isinstance(r.get('stderr'), bytes) else ''))
print('# seed %d: %d cases, %d errors' % (seed, n, bad))
