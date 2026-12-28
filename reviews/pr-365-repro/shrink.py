# shrink.py TREE FOUND.json KEY INDEX: drops keys (and text lines) while the case still differs from Neovim
import sys, json
sys.path.insert(0, sys.argv[1] + '/tools')
import conform as c
from concurrent.futures import ThreadPoolExecutor
d = json.load(open(sys.argv[2]))
if sys.argv[3] != '-': d = d[sys.argv[3]]
q = d[int(sys.argv[4])]
k = {x: q[x] for x in ('text', 'keys', 'ext') if x in q}
drv = sys.argv[1] + '/build/san/conform_drv'
def differ(cs):
    w = c.nvim(cs)
    with ThreadPoolExecutor(4) as x: g = list(x.map(lambda z: c.ours(drv, z), cs))
    return [('crashed' not in a) and ('error' not in b) and not c.same(b, a) for a, b in zip(w, g)]
assert differ([k])[0]
# shortest prefix
ps = [dict(k, keys=k['keys'][:i]) for i in range(1, len(k['keys']) + 1)]
r = differ(ps); k = ps[r.index(True)]
changed = True
while changed:
    changed = False
    cand = [dict(k, keys=k['keys'][:i] + k['keys'][i + 1:]) for i in range(len(k['keys']))]
    ls = k['text'].split('\n')
    cand += [dict(k, text='\n'.join(ls[:i] + ls[i + 1:])) for i in range(len(ls)) if len(ls) > 1]
    r = differ(cand)
    for x, ok in zip(cand, r):
        if ok: k = x; changed = True; break
print(json.dumps(k, ensure_ascii=False))
w = c.nvim([k])[0]; g = c.ours(drv, k)
print(' nvim', w.get('lines'), w.get('cursor'), w.get('view')); print(' ours', g.get('lines'), g.get('cursor'), g.get('view'))
