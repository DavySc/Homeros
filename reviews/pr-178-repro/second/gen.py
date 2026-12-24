#!/usr/bin/env python3
"""gen.py MODE N SEED DIR: the probe's texts (modes a b c) written to DIR with .cmd files of every character"""
import os, random, sys
src = open('tools/org_conform.py').read()
src = src[:src.rindex('\nmain()')]
g = {'__file__': os.path.abspath('tools/org_conform.py')}
exec(compile(src, 'org_conform', 'exec'), g)
mode, n, seed, d = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
os.makedirs(d, exist_ok=True)
r = random.Random(seed)
UNI = ['é', ' ', '٣', 'ß', '中', ' ', 'É', '²', '́', '\t', '\r', '\f', 'É:', 'x', '"', "'", '(', ')', '{', '}', '-', ']', '[', '<', '>', ':', '*', '\\', '#', '|', '\n', '\n\n', ' ']
def bend(t):
    t = list(t)
    for _ in range(r.randint(1, 6)):
        if not t: break
        i = r.randrange(len(t)); k = r.random()
        if k < .3: del t[i]
        elif k < .5: t.insert(i, t[i])
        elif k < .9: t.insert(i, r.choice(UNI))
        else: t[i] = r.choice(UNI)
    return ''.join(t)
for i in range(n):
    if mode == 'a': t = g['gen_open'](r)
    elif mode == 'b': t = bend(g['gen_open'](r))
    else:
        a = g['gen_open'](r).split('\n'); b = g['gen'](r).split('\n')
        m = []
        while a or b:
            s = a if (a and r.random() < .5) or not b else b
            m.append(s.pop(0))
        t = '\n'.join(m)
        if r.random() < .5: t = bend(t)
    p = os.path.join(d, '%s%05d.org' % (mode, i))
    b = t.encode()
    open(p, 'wb').write(b)
    open(p + '.cmd', 'w').write(' '.join(str(j) for j in range(len(b) + 1) if j == len(b) or (b[j] & 0xc0) != 0x80) + '\n')
