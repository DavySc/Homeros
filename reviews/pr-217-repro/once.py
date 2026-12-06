#!/usr/bin/env python3
"""every plant line's text (field 5, ¶ as newline) occurs exactly once in its file (field 4)"""
import sys, glob, os
bad = n = 0
for p in sorted(glob.glob('tests/plants/*.txt')):
    for i, l in enumerate(open(p, encoding='utf-8', errors='surrogateescape'), 1):
        l = l.rstrip('\n')
        if not l or l.startswith('#'): continue
        f = l.split('~', 5)
        if len(f) < 6: continue
        n += 1
        if not f[3]: continue
        try: s = open(f[3], encoding='utf-8', errors='surrogateescape').read()
        except OSError: print(f'{p}:{i}: no file {f[3]}'); bad += 1; continue
        c = s.count(f[4].replace('¶', '\n'))
        if c != 1: print(f'{p}:{i}: {c} times in {f[3]}: {f[0]}'); bad += 1
print(n, 'plant lines,', bad, 'not exactly once')
sys.exit(bad != 0)
