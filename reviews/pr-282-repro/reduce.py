# greedy reduction of one differing case: drop keys (a press with its release
# and drags as one unit) and text lines while it still differs from nvim
import sys, json, os
src = open('tools/conform.py').read().replace('\nmain()', '\n')
C = type(sys)('C'); C.__dict__['__file__'] = os.path.abspath('tools/conform.py'); exec(compile(src, 'conform', 'exec'), C.__dict__)
drv = sys.argv[1]; d = json.load(open(sys.argv[2]))[int(sys.argv[3])]; c = d['case']
known = [k for i, k in enumerate(json.load(open('tests/conform-known.json'))) if i != int(sys.argv[4])] if len(sys.argv) > 4 else []
def differs(cs):
    ws = C.nvim(cs)
    return [not C.same(C.ours(drv, x), w) and not C.known_rule(known, x) for x, w in zip(cs, ws)]
def units(keys):
    u, i = [], 0
    while i < len(keys):
        j = i + 1
        if keys[i].startswith('<LeftMouse'):
            while j < len(keys) and keys[j].startswith(('<LeftDrag', '<LeftRelease')):
                j += 1
                if keys[j-1].startswith('<LeftRelease'): break
        u.append(keys[i:j]); i = j
    return u
changed = True
while changed:
    changed = False
    us = units(c['keys'])
    tries = [dict(c, keys=sum(us[:i] + us[i+1:], [])) for i in range(len(us))]
    ls = c['text'].split('\n')[:-1]
    if len(ls) > 1: tries += [dict(c, text='\n'.join(ls[:i] + ls[i+1:]) + '\n') for i in range(len(ls))]
    for t, bad in zip(tries, differs(tries)):
        if bad: c = t; changed = True; break
w = C.nvim([c])[0]; g = C.ours(drv, c)
print(json.dumps(c, ensure_ascii=False)); print(' nvim', w['lines'][:6], w['cursor'], w.get('view')); print(' ours', g.get('lines', [])[:6], g.get('cursor'), g.get('view'))
