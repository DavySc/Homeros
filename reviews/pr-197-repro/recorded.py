#!/usr/bin/env python3
"""PR 197 review: tests/conform-recorded.json old against new, and the recorded Neovim results against live nvim.
usage: recorded.py CONFORM_PY old.json new.json"""
import sys, json
src = open(sys.argv[1]).read()
g = {'__name__': 'conform', '__file__': sys.argv[1]}
exec(compile(src.rstrip()[:-len('main()')], sys.argv[1], 'exec'), g)
old, new = json.load(open(sys.argv[2])), json.load(open(sys.argv[3]))
key = lambda c: json.dumps([c['text'], c['keys']])
o, n = {key(c): c for c in old}, {key(c): c for c in new}
gone = [k for k in o if k not in n]
changed = [k for k in o if k in n and o[k]['nvim'] != n[k]['nvim']]
added = [n[k] for k in n if k not in o]
mouse = [c for c in added if any('<Left' in k for k in c['keys'])]
print('old %d, new %d: %d gone, %d with another recorded result, %d added (%d with mouse keys)' % (len(old), len(new), len(gone), len(changed), len(added), len(mouse)))
for k in gone[:5]: print('  gone:', k[:200])
for k in changed[:5]: print('  changed:', k[:200])
want = g['nvim']([{k: v for k, v in c.items() if k != 'nvim'} for c in new])   # every field: main's cases carry more than text and keys
bad = [c for c, w in zip(new, want) if w != c['nvim']]
print('live nvim against the %d recorded results: %d differ' % (len(new), len(bad)))
for c in bad[:5]: print('  ', json.dumps(c['keys'])[:200])
