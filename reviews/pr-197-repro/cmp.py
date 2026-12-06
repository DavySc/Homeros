#!/usr/bin/env python3
"""PR 197 review: run cases (JSON list of {text, keys}) in nvim and in the conform driver with tools/conform.py's own code.
usage: cmp.py CONFORM_PY DRIVER cases.json"""
import sys, json
src = open(sys.argv[1]).read()
assert src.rstrip().endswith('main()')
g = {'__name__': 'conform', '__file__': sys.argv[1]}
exec(compile(src.rstrip()[:-len('main()')], sys.argv[1], 'exec'), g)
cases = json.load(open(sys.argv[3]))
want = g['nvim'](cases)
bad = 0
for c, w in zip(cases, want):
    o = g['ours'](sys.argv[2], c)
    ok = g['same'](o, w)
    bad += not ok
    print('%s %s' % ('same' if ok else 'DIFF', json.dumps(c['keys'], ensure_ascii=False)))
    if not ok or '-v' in sys.argv:
        if '-d' in sys.argv:
            ol = o.get('lines') or []
            i = next((i for i in range(max(len(ol), len(w['lines']))) if i >= len(ol) or i >= len(w['lines']) or ol[i] != w['lines'][i]), None)
            print('   cursor nvim %r ours %r; lines nvim %d ours %d; first line that differs: %r' % (w['cursor'], o.get('cursor') or o, len(w['lines']), len(ol), i))
            if i is not None: print('     nvim %r\n     ours %r' % (w['lines'][i][:70] if i < len(w['lines']) else None, ol[i][:70] if i < len(ol) else None))
            continue
        print('   text  %s\n   nvim  %r %r\n   ours  %r %r' % (json.dumps(c['text'], ensure_ascii=False)[:200], w['lines'][:8], w['cursor'], (o.get('lines') or [])[:8], o.get('cursor') or o))
print('%d cases, %d differ' % (len(cases), bad))
