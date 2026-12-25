#!/usr/bin/env python3
"""Every plant in tests/plants/*.txt must apply exactly once: field 5's text (¶ a newline) occurs once in field 4's file."""
import glob, sys
bad = n = 0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i, line in enumerate(open(f, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line or line.startswith('#'): continue
        p = line.split('~', 5)
        if len(p) < 6: print(f'{f}:{i}: {len(p)} fields'); bad += 1; continue
        n += 1
        try: c = open(p[3], encoding='utf-8').read().count(p[4].replace('¶', '\n'))
        except OSError as e: c = -1
        if c != 1: print(f'{f}:{i}: applies {c} times: {p[0]}'); bad += 1
print(n, 'plants,', bad, 'bad')
