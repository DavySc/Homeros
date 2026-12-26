#!/usr/bin/env python3
# usage: cls.py SEED [N] : the seed's differing cases again (both streams, as conform.py makes them), on the PR's driver and
# the base's; those with one of this PR's keys shortened while the PR's driver still differs from Neovim.  Also every case a
# known rule covers, with whether it differs.
import sys, json, random, re
from sh import g
NEW = re.compile(r'<Home>|<End>|<Page|ZZ|g[;,]|gi|g[nN]|[\]\[][pP]')
seed = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 2000
r = random.Random(seed); cases = [g['gen_case'](r) for _ in range(n)]
rm = random.Random(seed * 7919 + 1); cases += [g['gen_mouse'](rm) for _ in range(n // 5)]
known = json.load(open('/home/claude/pr/tests/conform-known.json'))
want = g['nvim'](cases)
from concurrent.futures import ThreadPoolExecutor
with ThreadPoolExecutor(4) as x: got = list(x.map(lambda c: g['ours']('./drv-pr2', c), cases))
def differ(c):
    w = g['nvim']([c])[0]; o = g['ours']('./drv-pr2', c)
    return None if g['same'](o, w) else (w, o)
out = []; rules = {}
for i, (c, w, o) in enumerate(zip(cases, want, got)):
    k = g['known_rule'](known, c); d = not g['same'](o, w)
    if k and 'error' not in o:
        rules.setdefault(k['why'][:60], [0, 0])[0 if d else 1] += 1
        continue
    if not d: continue
    ks = ''.join(c['keys']); b = g['ours']('./drv-base', c)
    line = '#%d %s new-keys=%s base=%s' % (i, c.get('ext', ''), bool(NEW.search(ks)), 'same-as-nvim' if g['same'](b, w) else 'same-as-pr' if b.get('lines') == o.get('lines') and b.get('cursor') == o.get('cursor') else 'other')
    if NEW.search(ks) and 'Mouse' not in ks:
        keys = list(c['keys']); ch = True
        while ch:
            ch = False
            for j in range(len(keys)):
                t = keys[:j] + keys[j + 1:]
                if differ(dict(c, keys=t)): keys = t; ch = True; break
        w2, o2 = differ(dict(c, keys=keys)); b2 = g['ours']('./drv-base', dict(c, keys=keys))
        line += ' | short: %s nvim %s ours %s lines %s base %s' % (''.join(keys), w2['cursor'], o2.get('cursor', o2), 'same' if w2['lines'] == o2.get('lines') else 'differ', 'as-nvim' if g['same'](b2, w2) else 'as-pr' if b2.get('cursor') == o2.get('cursor') and b2.get('lines') == o2.get('lines') else 'other')
        out.append(dict(c, keys=keys))
    else: line += ' | ' + ks[:150]
    print(line, flush=True)
print('rules (differ, equal):', json.dumps(rules, ensure_ascii=False, indent=0))
json.dump(out, open('seed2-%d-red.json' % seed, 'w'), ensure_ascii=True)
