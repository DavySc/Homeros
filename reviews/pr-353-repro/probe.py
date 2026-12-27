#!/usr/bin/env python3
# usage: probe.py CONFORM_PY DRIVER cases.json [DRIVER2]   or   probe.py CONFORM_PY DRIVER gen:STREAM:N:SEED [DRIVER2]
# Runs cases in nvim (through the given conform.py's harness) and in one or two drivers; prints each difference.
import sys, json, random, os
src = open(sys.argv[1]).read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': os.path.abspath(sys.argv[1])}
src = src.replace("'<C-p>': 16,", "'<C-p>': 16, '<C-c>': 3, '<C-q>': 17, '<C-j>': 10, '<C-m>': 13, '<C-n>': 14,")
exec(compile(src, sys.argv[1], 'exec'), g)
spec = sys.argv[3]
if spec.startswith('gen:'):
    _, stream, n, seed = spec.split(':')
    r = random.Random(int(seed))
    cases = [g['gen_' + stream](r) for _ in range(int(n))]
else:
    cases = json.load(open(spec))
want = g['nvim'](cases)
known = json.load(open(os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), '..', 'tests', 'conform-known.json')))
for drv in sys.argv[2:3] + sys.argv[4:]:
    bad = kn = 0
    for c, w in zip(cases, want):
        got = g['ours'](drv, c)
        if g['same'](got, w): continue
        if 'error' not in got and g['known_rule'](known, c): kn += 1; continue
        bad += 1
        if bad <= int(os.environ.get('SHOW', 8)):
            print('DIFF %s\n  text=%s\n  keys=%s\n  nvim %r %r\n  ours %r %r' % (drv, json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), w['lines'], w['cursor'], got.get('lines'), got.get('cursor') or got))
    print('%s: %d cases, %d differ, %d known' % (drv, len(cases), bad, kn))
