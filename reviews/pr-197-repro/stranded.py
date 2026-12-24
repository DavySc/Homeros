#!/usr/bin/env python3
"""Every plant in tests/plants/*.txt must apply exactly once (run in the repo's root)."""
import glob
bad = n = 0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for ln in open(f):
        ln = ln.rstrip('\n')
        if not ln or ln.startswith('#'): continue
        p = ln.split('~', 5)
        n += 1
        c = open(p[3]).read().count(p[4].replace('¶', '\n'))
        if c != 1: print('APPLIES %d TIMES' % c, f, p[0]); bad += 1
print(n, 'plants,', bad, 'do not apply exactly once')
