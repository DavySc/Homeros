#!/usr/bin/env python3
"""applyonce.py ROOT: every plant of ROOT/tests/plants/*.txt must apply exactly once."""
import sys, glob, os
root, bad, n = sys.argv[1], 0, 0
for f in sorted(glob.glob(root + '/tests/plants/*.txt')):
    for line in open(f):
        line = line.rstrip('\n')
        if not line or line.startswith('#'): continue
        p = line.split('~', 5)
        n += 1
        c = open(os.path.join(root, p[3])).read().count(p[4].replace('¶', '\n'))
        if c != 1: bad += 1; print('applies %d times: %s' % (c, p[0]))
print('%d plants, %d do not apply exactly once' % (n, bad))
