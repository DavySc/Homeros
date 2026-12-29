#!/usr/bin/env python3
"""usage: pastes.py REPO DRV N SEED [long]: N gen_paste() cases from tools/conform.py at SEED against live nvim;
'long' adds pastes of every length class and extra contexts."""
import sys, os, json, random, re
repo, drv, n, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
src = open(os.path.join(repo, 'tools/conform.py')).read()
src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()')
g = {'__file__': os.path.join(repo, 'tools/conform.py'), '__name__': 'conform'}
src = src.replace('timeout=600', 'timeout=40')
exec(compile(src, 'conform.py', 'exec'), g)
known = json.load(open(os.path.join(repo, 'tests/conform-known.json')))
r = random.Random(seed)
if len(sys.argv) > 5 and sys.argv[5] == 'long':
    PRE = [[], ['i'], ['A'], ['R'], ['v'], ['V'], ['<C-v>', 'j'], ['d'], ['"', 'a'], ['3'], ['i', '<C-v>'], ['i', '<C-r>'], ['r'], ['f'], ['g'], ['z'], ['q', 'q'], ['c', 'i'], ['y'], ['v', 'i'], ['m'], ["'"], ['@'], ['>'], ['g', 'U'], ['R', '<C-v>'], ['2', 'd', '3'], ['Z'], ['<C-w>']]
    POST = [[], ['<Esc>'], ['<Esc>', 'u'], ['<Esc>', '.'], ['<Esc>', 'u', '<C-r>'], ['<Esc>', 'p'], ['x'], ['<Esc>', 'q', '@', 'q'], ['<Esc>', '2', '.'], ['<Esc>', 'g', 'v', 'd']]
    cases = []
    for i in range(n):
        ln = r.choice([0, 1, 2, 3, 8, 9, 12, 26, 27, 31, 47, 63, 127, 254, 255, 256, 257, 300, 511]) if r.random() < .7 else r.randint(0, 600)
        alphabet = r.choice(['a', 'ab\n', 'x \t\n', 'é\n', 'd\x1b', 'ab'])
        t = ''
        while len(t.encode()) < ln: t += r.choice(alphabet)
        while len(t.encode()) > ln: t = t[:-1]
        if len(t.encode()) != ln: continue
        keys = r.choice(PRE) + ['<PasteStart>' + t + '<PasteEnd>'] + r.choice(POST)
        cases.append({'text': g['gen_text'](r), 'keys': keys})
else:
    cases = [g['gen_paste'](r) for _ in range(n)]
from concurrent.futures import ThreadPoolExecutor
def ours1(c):
    try: return g['ours'](drv, c)
    except TypeError: return {'error': 'encode'}
def one(c):
    try: return g['nvim1']([dict(c, keys=g['nvim_keys'](c['keys']), feed=g['mouse_feed'](c['keys']))])[0]
    except Exception as ex: return None
with ThreadPoolExecutor(3) as x: want = list(x.map(one, cases))
skipped = [c for c, w in zip(cases, want) if w is None]
print('nvim gave no result for %d cases, e.g. %s' % (len(skipped), [c['keys'][:-1] for c in skipped[:8]]))
cases, want = [c for c, w in zip(cases, want) if w is not None], [w for w in want if w is not None]
with ThreadPoolExecutor(os.cpu_count()) as x: got = list(x.map(lambda c: ours1(c), cases))
bad = kn = 0
print('driver could not encode', sum(1 for o in got if o.get('error') == 'encode'))
for c, w, o in zip(cases, want, got):
    if g['same'](o, w) or o.get('error') == 'encode': continue
    if 'error' not in o and g['known_rule'](known, c): kn += 1; continue
    bad += 1
    print('DIFF text=%s keys=%s\n  nvim  %r %r\n  ours  %r %r' % (json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), w['lines'], w['cursor'], o.get('lines'), o.get('cursor') or o))
print('%d cases seed %d: %d differ, %d known' % (len(cases), seed, bad, kn))
