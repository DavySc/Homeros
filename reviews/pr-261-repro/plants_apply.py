#!/usr/bin/env python3
"""Every plant line of tests/plants/*.txt: its text (field 5, ¶ a newline)
occurs exactly once in its file (field 4).  usage: plants_apply.py [ROOT]"""
import glob, os, sys
root = sys.argv[1] if len(sys.argv) > 1 else '.'
n = bad = 0
for p in sorted(glob.glob(os.path.join(root, 'tests/plants/*.txt'))):
    for ln, line in enumerate(open(p, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line or line.startswith('#'): continue
        f = line.split('~', 5)
        if len(f) < 6: print(f'{p}:{ln}: {len(f)} fields'); bad += 1; continue
        n += 1
        try: src = open(os.path.join(root, f[3]), encoding='utf-8', errors='surrogateescape').read()
        except OSError as e: print(f'{p}:{ln}: {e}'); bad += 1; continue
        c = src.count(f[4].replace('¶', '\n'))
        if c != 1: print(f'{p}:{ln}: occurs {c} times in {f[3]}: {f[0]}'); bad += 1
print(f'{n} plants, {bad} do not apply once')
sys.exit(bad != 0)
