#!/usr/bin/env python3
# usage: p2.py CONFORM_PY cases.json OUT.json DRIVER [DRIVER2] ; env N=sample size, SEED
# Runs the cases in Neovim (conform.py's harness) and the drivers; prints one short line per difference, saves all to OUT.
import sys, json, random, os
from concurrent.futures import ThreadPoolExecutor
src = open(sys.argv[1]).read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': os.path.abspath(sys.argv[1])}
exec(compile(src, sys.argv[1], 'exec'), g)
g['CODES'].update({'<C-%s>' % chr(c + 96): c for c in range(1, 27) if '<C-%s>' % chr(c + 96) not in g['CODES']}, **{'<C-@>': 0, '<C-^>': 30})
cases = json.load(open(sys.argv[2]))
if os.environ.get('N') and int(os.environ['N']) < len(cases):
    cases = random.Random(int(os.environ.get('SEED', 1))).sample(cases, int(os.environ['N']))
want = g['nvim'](cases)
known = json.load(open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '..', 'tests', 'conform-known.json')))
texts = sorted(set(c['text'] for c in cases))
out = []
def short(ls, other):
    for i, (a, b) in enumerate(zip(ls, other)):
        if a != b: return '%d:%r' % (i + 1, a[:60])
    return 'nlines %d' % len(ls)
for drv in sys.argv[4:]:
    with ThreadPoolExecutor(4) as x: gots = list(x.map(lambda c: g['ours'](drv, c), cases))
    bad = kn = 0
    for c, w, got in zip(cases, want, gots):
        if g['same'](got, w): continue
        if 'error' not in got and g['known_rule'](known, c): kn += 1; continue
        bad += 1
        out.append({'drv': drv, 'case': c, 'nvim': w, 'ours': got if 'error' in got else {'lines': got['lines'], 'cursor': got['cursor']}})
        if 'error' in got: print('ERR  T%d%s %s -> %s' % (texts.index(c['text']), c.get('ext', ''), ''.join(c['keys']), str(got)[:300]))
        elif bad <= int(os.environ.get('SHOW', 40)):
            print('DIFF T%d%s %-40s nvim %s %s | ours %s %s' % (texts.index(c['text']), c.get('ext', ''), ''.join(c['keys']), w['cursor'], short(w['lines'], got['lines']), got['cursor'], short(got['lines'], w['lines'])))
    print('%s: %d cases, %d differ, %d known' % (drv, len(cases), bad, kn))
json.dump(out, open(sys.argv[3], 'w'), ensure_ascii=True, indent=0)
