#!/usr/bin/env python3
"""one.py DRIVER CONFORM [OLD_CONFORM] < cases.jsonl: each case in Neovim (the
feed of CONFORM, and of OLD_CONFORM when given) and in the driver."""
import sys, json, re
def load(p):
    src = open(p).read(); g = {'__name__': 'c'}
    exec(compile(src.rstrip()[:-len('main()')], p, 'exec'), g); return g
drv, new = sys.argv[1], load(sys.argv[2])
A = [a for a in sys.argv if a != '-v']; old = load(A[3]) if len(A) > 3 else None
kn = json.load(open('tests/conform-known.json'))
def V(r):
    if 'lines' not in r: return r
    import hashlib
    L = r['lines']
    return ('%d lines %s' % (len(L), hashlib.md5('\n'.join(L).encode(errors='surrogateescape')).hexdigest()[:6]), [l[:40] for l in L if not re.match(r'line \d+ foo\. bar@baz \(x\) end$', l)][:4], r.get('cursor'), r.get('view'))
for ln in sys.stdin:
    if not ln.strip() or ln[0] == '#': continue
    c = json.loads(ln)
    a = new['nvim1']([dict(c, feed=new['mouse_feed'](c['keys']))])[0]
    o = new['ours'](drv, c)
    s = 'same' if new['same'](o, a) else 'DIFF'
    if old:
        b = new['nvim1']([dict(c, feed=old['mouse_feed'](c['keys']))])[0]
        s += ' oldfeed:' + ('=new' if a == b else 'CHANGES (ours %s old)' % ('same as' if new['same'](o, b) else 'differs from'))
    print(s, 'known' if new['known_rule'](kn, c) else '', json.dumps(c['keys'], ensure_ascii=False))
    if s.startswith('DIFF') or '-v' in sys.argv:
        print('   nvim', V(a)); print('   ours', V(o))
        if old and a != b: print('   nvim(old feed)', V(b))
