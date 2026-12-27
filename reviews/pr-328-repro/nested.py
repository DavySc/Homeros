#!/usr/bin/env python3
# PR 328 review: one drag of a line in NESTED layouts against live Neovim
# (tools/conform.py's gen_line only makes windows along one axis).
# usage: nested.py build/san/conform_drv N SEED
import os, sys, json, random
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, '..', '..', 'tools', 'conform.py')).read()
drv, n, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
sys.argv = [sys.argv[0]]
exec(src[:src.rindex('\nmain()')])
r = random.Random(seed)
def layout():
    return ['<C-w>' + r.choice('svsvw') for _ in range(r.randint(2, 5))]
cases, base = [], []
for _ in range(n):
    keys = layout()
    vert = r.random() < .5
    p = (r.randrange(22), r.randrange(80))   # not row 22, the last status line: it stays here on purpose
    q = (r.randrange(24), p[1]) if not vert else (p[0], r.randrange(80))
    if q == p: q = (p[0] ^ 1, p[1]) if not vert else (p[0], p[1] ^ 1)
    text = ''.join('%d x\n' % i for i in range(60))
    cases.append({'text': text, 'keys': keys + [MOUSE[0] % p, MOUSE[1] % q, MOUSE[2] % q]})
    base.append({'text': text, 'keys': keys + [MOUSE[0] % p, MOUSE[2] % p]})
want = nvim(cases + base)
want, bw = want[:n], want[n:]
with ThreadPoolExecutor(os.cpu_count()) as x: got = list(x.map(lambda c: ours(drv, c), cases + base))
got, bg = got[:n], got[n:]
moved = bad = 0
for c, w, b, g, gb in zip(cases, want, bw, got, bg):
    if w.get('size') != b.get('size'): moved += 1
    if g.get('size') != w.get('size') or 'error' in g:
        bad += 1
        if bad <= 40: print('DIFF keys=%s\n  press and release alone: nvim %r ours %r\n  nvim %r\n  ours %r' % (' '.join(c['keys']), b.get('size'), gb.get('size'), w.get('size'), g.get('size') or g))
print('seed %d: %d cases, %d where the drag moved a line in Neovim, %d sizes differ' % (seed, n, moved, bad))
