#!/usr/bin/env python3
"""PR 197 review: shrink differing cases (fresh.py's out.json) by dropping keys while nvim and the driver still differ.
usage: shrink.py CONFORM_PY DRIVER diffs.json"""
import sys, json
src = open(sys.argv[1]).read()
g = {'__name__': 'conform', '__file__': sys.argv[1]}
exec(compile(src.rstrip()[:-len('main()')], sys.argv[1], 'exec'), g)
def differ(c):
    w = g['nvim1']([dict(c, feed=g['mouse_feed'](c['keys']))])[0]
    o = g['ours'](sys.argv[2], c)
    return not g['same'](o, w), w, o
for c in json.load(open(sys.argv[3])):
    c = {'text': c['text'], 'keys': c['keys']}
    ch = True
    while ch:
        ch = False
        for i in range(len(c['keys'])):
            t = dict(c, keys=c['keys'][:i] + c['keys'][i + 1:])
            if t['keys'] and differ(t)[0]: c, ch = t, True; break
    ls = c['text'].split('\n')
    ch = True
    while ch and len(ls) > 2:
        ch = False
        for i in range(len(ls) - 1):
            t = dict(c, text='\n'.join(ls[:i] + ls[i + 1:]))
            if differ(t)[0]: c, ls, ch = t, ls[:i] + ls[i + 1:], True; break
    d, w, o = differ(c)
    print(json.dumps(c, ensure_ascii=False)); print('   nvim', w['lines'][:6], w['cursor']); print('   ours', (o.get('lines') or [])[:6], o.get('cursor') or o)
