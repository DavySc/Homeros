#!/usr/bin/env python3
# shrink.py DRIVER JSON-CASE: drops keys while Neovim and the driver still differ
import sys, os, json
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, 'conform_rkt.py')).read().replace('\nmain()\n', '\n')
m = {}; exec(compile(src, 'conform_rkt', 'exec'), m)
c = json.loads(sys.argv[2]); c.setdefault('ext', '.rkt')
def diff(k):
    d = dict(c, keys=k)
    w = m['nvim']([d])[0]; g = m['ours'](sys.argv[1], d)
    return not m['same'](g, w), w, g
k = c['keys']; i = 0
while i < len(k):
    t = k[:i] + k[i+1:]
    if t and diff(t)[0]: k = t
    else: i += 1
_, w, g = diff(k)
print(json.dumps({'text': c['text'], 'keys': k}, ensure_ascii=False)); print('nvim', w['lines'], w['cursor']); print('ours', g.get('lines'), g.get('cursor') or g)
