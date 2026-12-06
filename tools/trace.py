"""Requirements traceability (DO-178C's, Davy 2026-12-01): every
requirement in design/FEATURES.md carries an id (<a id="F2.3"></a>), and a
test that checks one names it (F2.3) in tests/ or tools/conform.py.  Fails
on a cited id FEATURES.md lacks, on a requirement no test cites unless
tests/trace-known.txt lists it (that list only shrinks), and on a listed id
a test now cites.  A requirement marked **out** as a whole (a scope decision) needs no test."""
import glob, re, sys

ids, out = [], set()
for line in open('design/FEATURES.md'):
    for i in re.findall(r'<a id="(F\d+\.\d+)"></a>', line):
        ids.append(i)
        if re.match(r'- <a id="F[\d.]+"></a>[^|]*: \*\*out\*\*', line): out.add(i)   # a whole item out, not a key in a row
cited = {}
for f in sorted(glob.glob('tests/*.[ch]') + glob.glob('tests/*.py') + glob.glob('tests/*.lua') + glob.glob('tests/flow_*.txt') + ['tools/conform.py']):
    for i in re.findall(r'\bF\d+\.\d+\b', open(f, errors='replace').read()):
        cited.setdefault(i, f)
known = {l.split()[0] for l in open('tests/trace-known.txt') if l.strip() and l[0] != '#'}
bad = [f'trace: FAIL {i} is in design/FEATURES.md twice' for i in sorted({i for i in ids if ids.count(i) > 1})]
bad += [f'trace: FAIL {f} cites {i}, which design/FEATURES.md lacks' for i, f in sorted(cited.items()) if i not in ids]
bad += [f'trace: FAIL {i} has no test' for i in ids if i not in cited and i not in known and i not in out]
bad += [f'trace: FAIL tests/trace-known.txt lists {i}, which design/FEATURES.md lacks' for i in sorted(known) if i not in ids]
bad += [f'trace: FAIL {i} has a test now ({cited[i]}), so off tests/trace-known.txt' for i in sorted(known) if i in cited]
need = [i for i in ids if i not in out]
print(f'trace: {sum(i in cited for i in need)} of {len(need)} requirements are named by a test')
for b in bad: print(b)
sys.exit(1 if bad else 0)
