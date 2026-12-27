#!/usr/bin/env python3
"""reduce.py CONFORM DRIVER < cases.jsonl: drop keys (a press with its drags
and release as one unit) and text lines while the case still differs from
Neovim and no known rule matches it; prints the reduced cases as JSON lines."""
import sys, json, os
def load(p):
    src = open(p).read(); g = {'__name__': 'c'}
    exec(compile(src.rstrip()[:-len('main()')], p, 'exec'), g); return g
C = load(sys.argv[1]); drv = sys.argv[2]
kn = json.load(open(os.path.join(os.path.dirname(sys.argv[1]), '..', 'tests', 'conform-known.json')))
def bad(c):
    if not c['keys']: return False
    w = C['nvim1']([dict(c, feed=C['mouse_feed'](c['keys']))])[0]
    if 'crashed' in w: return False
    g = C['ours'](drv, c)
    return not C['same'](g, w) and not C['known_rule'](kn, c)
def units(keys):
    u = []
    for k in keys:
        if u and (k.startswith('<LeftDrag') or k.startswith('<LeftRelease')) and u[-1][0].startswith('<Left'): u[-1].append(k)
        else: u.append([k])
    return u
def red(c):
    ch = True
    while ch:
        ch = False
        u = units(c['keys']); i = 0
        while i < len(u):
            t = dict(c, keys=[k for j, x in enumerate(u) if j != i for k in x])
            if bad(t): c, u, ch = t, u[:i] + u[i+1:], True
            else: i += 1
        L = c['text'].split('\n'); i = len(L) - 2
        while i >= 0 and len(L) > 2:
            t = dict(c, text='\n'.join(L[:i] + L[i+1:]))
            if bad(t): c, L, ch = t, L[:i] + L[i+1:], True
            i -= 1
    return c
for ln in sys.stdin:
    d = json.loads(ln); c = d.get('case', d)
    if not bad(c): print(json.dumps(dict(gone=c['keys']))); continue
    print(json.dumps(red(c), ensure_ascii=False), flush=True)
