"""Extern functions of the editor that no path from main reaches: `make
unused` links it with --gc-sections and this reads what the linker dropped
(build/unused/log), leaving out static functions (they follow their extern
caller).  Fails on one tests/unused-known.txt lacks, and on a listed one
that is reached now or gone, so the list is exact.
usage: unused.py objects"""
import re, subprocess, sys

dropped = set(re.findall(r"'\.text\.(\w+)' in file '([^']+)'", open('build/unused/log').read()))
seen = set()
for o in sys.argv[1:]:
    nm = subprocess.run(['nm', '-g', '--defined-only', o], capture_output=True, text=True, check=True).stdout
    seen |= {f"{o[len('build/unused/o/'):-2]}.c {f}" for f in re.findall(r' T (\w+)', nm) if (f, o) in dropped}
known = {' '.join(l.split()[:2]) for l in open('tests/unused-known.txt') if l.strip() and l[0] != '#'}
bad = [f'FAIL nothing in the editor calls it: {f}' for f in sorted(seen - known)]
bad += [f'FAIL called now, or gone, so off tests/unused-known.txt: {f}' for f in sorted(known - seen)]
print(f'unused: {len(seen)} extern functions main never reaches')
for b in bad: print(b)
sys.exit(1 if bad else 0)
