"""Extern functions that no path from a program's main reaches: `make
unused` links each program (the editor, and each program of its own beside
it) with --gc-sections, and this reads what each link dropped
(build/unused/<program>.log), leaving out static functions (they follow
their extern caller).  A function is unused when every link that holds its
file drops it, keyed by function and file per link.  Fails on one
tests/unused-known.txt lacks, and on a listed one that is reached now or
gone, so the list is exact.
usage: unused.py program objects... -- [program objects... --]"""
import re, subprocess, sys

links, cur = [], None
for a in sys.argv[1:]:
    if a == '--': cur = None
    elif cur is None: cur = (a, []); links.append(cur)
    else: cur[1].append(a)
kept = {}   # (function, file): kept by some link that holds the file
for prog, objs in links:
    dropped = set(re.findall(r"'\.text\.(\w+)' in file '([^']+)'", open(f'build/unused/{prog}.log').read()))
    for o in objs:
        nm = subprocess.run(['nm', '-g', '--defined-only', o], capture_output=True, text=True, check=True).stdout
        for f in re.findall(r' T (\w+)', nm): kept[f, o] = kept.get((f, o), False) or (f, o) not in dropped
seen = {f"{o[len('build/unused/o/'):-2]}.c {f}" for (f, o), k in kept.items() if not k}
known = {' '.join(l.split()[:2]) for l in open('tests/unused-known.txt') if l.strip() and l[0] != '#'}
bad = [f'FAIL nothing in its program calls it: {f}' for f in sorted(seen - known)]
bad += [f'FAIL called now, or gone, so off tests/unused-known.txt: {f}' for f in sorted(known - seen)]
print(f'unused: {len(seen)} extern functions no main reaches')
for b in bad: print(b)
sys.exit(1 if bad else 0)
