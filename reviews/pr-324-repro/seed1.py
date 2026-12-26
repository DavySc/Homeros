#!/usr/bin/env python3
# seed1.py make  : the cases `make conform` (seed 1, 2000) generates and Neovim's answers, saved to seed1.json
# seed1.py DRIVER: how many of them differ in DRIVER (known differences left out), as `make conform` would say
import sys, json, random, os
from concurrent.futures import ThreadPoolExecutor
P = '/home/claude/pr/tools/conform.py'
src = open(P).read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': P}
exec(compile(src, P, 'exec'), g)
if sys.argv[1] == 'make':
    r = random.Random(1); cases = [g['gen_case'](r) for _ in range(2000)]
    rm = random.Random(1 * 7919 + 1); cases += [g['gen_mouse'](rm) for _ in range(400)]
    json.dump({'cases': cases, 'want': g['nvim'](cases)}, open('seed1.json', 'w')); sys.exit()
d = json.load(open(os.path.dirname(os.path.abspath(__file__)) + '/seed1.json'))
known = json.load(open('/home/claude/pr/tests/conform-known.json'))
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda c: g['ours'](sys.argv[1], c), d['cases']))
bad = sum(1 for c, w, o in zip(d['cases'], d['want'], got) if not g['same'](o, w) and ('error' in o or not g['known_rule'](known, c)))
print('%d differ' % bad); sys.exit(1 if bad else 0)
