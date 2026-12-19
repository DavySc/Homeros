#!/usr/bin/env python3
# once.py [FILE...]: every plant line (tests/plants/*.txt by default) names text that occurs exactly once in its file
import glob, sys
bad = n = 0
for f in sys.argv[1:] or sorted(glob.glob('tests/plants/*.txt')):
    for i, l in enumerate(open(f, encoding='utf-8').read().split('\n'), 1):
        if not l or l.startswith('#'): continue
        p = l.split('~', 5)
        if len(p) != 6: print('%s:%d: %d fields' % (f, i, len(p))); bad += 1; continue
        n += 1
        try: c = open(p[3], encoding='utf-8').read().count(p[4].replace('¶', '\n'))
        except OSError as e: c = -1
        if c != 1 or p[4] == p[5]: print('%s:%d: %d times in %s: %s' % (f, i, c, p[3], p[0])); bad += 1
print('%d plants, %d bad' % (n, bad))
sys.exit(bad != 0)
