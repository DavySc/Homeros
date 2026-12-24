"""Requirements traceability (DO-178C's, Davy 2026-12-01): every
requirement in design/FEATURES.md carries an id (<a id="F2.3"></a>), and a
test that checks one names it (F2.3) in tests/ or tools/conform.py.  A name
counts only in a test file that some plant (tests/plants/) shows can fail; the
plant need not be about that requirement, so this is no proof of each.  Fails
on a cited id FEATURES.md lacks, on a requirement no test cites unless
tests/trace-known.txt lists it (that list only shrinks), and on a listed id
a test now cites.  A requirement marked **out** as a whole (a scope decision) needs no test.

What main implements has one source, design/status.txt: a row for every
requirement, package and language.  The status tables of README.md,
design/DESIGN.md and design/FEATURES.md (between <!-- status:NAME --> and
<!-- status:end -->) are made from it; this fails while one differs, and
--write rewrites them.  It also fails on a built requirement no test names,
on a src/ directory no package or two claim, and on a package directory
that is not there."""
import glob, os, re, sys

ids, out = [], set()
for line in open('design/FEATURES.md'):
    for i in re.findall(r'<a id="(F\d+\.\d+)"></a>', line):
        ids.append(i)
        if re.match(r'- <a id="F[\d.]+"></a>[^|]*: \*\*out\*\*', line): out.add(i)   # a whole item out, not a key in a row
planted = {w for p in glob.glob('tests/plants/*.txt') for l in open(p) if l[0] != '#' and l.count('~') == 5 for w in re.findall(r'\w+', re.sub(r'\b(WIN|STEP)=\S+', '', l.split('~')[1]))}
cited = {}
for f in sorted(glob.glob('tests/*.[ch]') + glob.glob('tests/*.py') + glob.glob('tests/*.lua') + ['tools/conform.py']) + sorted(glob.glob('tests/flow_*.txt')):
    if os.path.basename(f).split('.')[0].removeprefix('test_') not in planted: continue
    for i in re.findall(r'\bF\d+\.\d+\b', open(f, errors='replace').read()):
        cited.setdefault(i, f)
known = {l.split()[0] for l in open('tests/trace-known.txt') if l.strip() and l[0] != '#'}
bad = [f'trace: FAIL {i} is in design/FEATURES.md twice' for i in sorted({i for i in ids if ids.count(i) > 1})]
bad += [f'trace: FAIL {f} cites {i}, which design/FEATURES.md lacks' for i, f in sorted(cited.items()) if i not in ids]
bad += [f'trace: FAIL {i} has no test with a plant' for i in ids if i not in cited and i not in known and i not in out]
bad += [f'trace: FAIL tests/trace-known.txt lists {i}, which design/FEATURES.md lacks' for i in sorted(known) if i not in ids]
bad += [f'trace: FAIL {i} has a test now ({cited[i]}), so off tests/trace-known.txt' for i in sorted(known) if i in cited]

rows, sec = {'packages': [], 'languages': [], 'features': []}, None
for l in open('design/status.txt'):
    if l.startswith('['): sec = l.strip()[1:-1]
    elif l.strip() and l[0] != '#': rows.setdefault(sec, []).append([x.strip() for x in l.split('|')])
bad += [f'trace: FAIL status.txt: no section [{k}]' for k in rows if k not in ('packages', 'languages', 'features')]
bad += [f'trace: FAIL status.txt: {r[0]} has {len(r)} fields, not 5, or state {r[1:2]}' for v in rows.values() for r in v
        if len(r) != 5 or r[1] not in ('built', 'partial', 'planned', 'paused', 'out')]
rows = {k: [r for r in v if len(r) == 5] for k, v in rows.items()}
st, every = {r[0]: r[1] for v in rows.values() for r in v}, [r[0] for v in rows.values() for r in v]
bad += [f'trace: FAIL status.txt has {i} twice' for i in sorted({i for i in every if every.count(i) > 1})]
fs = [r[0] for r in rows['features']]
bad += [f'trace: FAIL status.txt lacks {i}' for i in ids if i not in fs]
bad += [f'trace: FAIL status.txt has {i}, which design/FEATURES.md lacks' for i in fs if i not in ids]
bad += [f'trace: FAIL status.txt: {i} is built, but no test names it' for i in fs if st[i] == 'built' and i not in cited]
bad += [f'trace: FAIL status.txt: {i} is out in one of status.txt and design/FEATURES.md only' for i in ids if (st.get(i) == 'out') != (i in out)]
owned = [d for r in rows['packages'] for d in r[3].split()]
mods = sorted(os.path.dirname(d) for d in glob.glob('src/*/') if glob.glob(d + '*.c'))
bad += [f'trace: FAIL status.txt: no package owns {d}, or two do' for d in mods if owned.count(d) != 1]
bad += [f'trace: FAIL status.txt: {d} has no .c file' for d in owned if d not in mods]

def table(head, body): return '| ' + ' | '.join(head) + ' |\n|' + '---|' * len(head) + '\n' + ''.join('| ' + ' | '.join(r) + ' |\n' for r in body)
legend = 'Made by `python3 tools/trace.py --write` from `design/status.txt`; edit that file, not this table. built: on main and tested; partial: on main, the note says what is missing; planned: nothing on main; paused: Davy paused the work, the note says what is on main; out: Davy\'s scope decision.\n\n'
render = {
    'packages': legend + table(['Package', 'Directories', 'State', 'On main'], [[r[0][1:] + '. ' + r[2], ' '.join(f'`{d}`' for d in r[3].split()), r[1], r[4]] for r in rows['packages']]),
    'languages': table(['Language', 'State', 'On main'], [[r[2], r[1], r[4]] for r in rows['languages']]),
    'features': legend + table(['Requirement', 'State', 'Test', 'On main'], [[f'[{r[0]}](#{r[0]}) {r[2]}', r[1], cited.get(r[0], ''), r[4]] for r in rows['features']]),
}
for doc, names in (('README.md', ('packages', 'languages')), ('design/DESIGN.md', ('packages',)), ('design/FEATURES.md', ('features',))):
    s = open(doc).read()
    new = re.sub(r'(<!-- status:(\w+) -->\n).*?(<!-- status:end -->)', lambda m: m[1] + render[m[2]] + m[3] if m[2] in render else m[0], s, flags=re.S)
    bad += [f'trace: FAIL {doc} has no {n} status table' for n in names if s.count(f'<!-- status:{n} -->') != 1]
    if new != s and '--write' in sys.argv: open(doc, 'w').write(new)
    elif new != s: bad.append(f'trace: FAIL {doc}\'s status table differs from design/status.txt (python3 tools/trace.py --write)')

need = [i for i in ids if i not in out]
print(f'trace: {sum(i in cited for i in need)} of {len(need)} requirements are named by a test; ' +
      ', '.join(f'{sum(r[1] == s for r in rows["features"])} {s}' for s in ('built', 'partial', 'planned', 'paused', 'out')))
for b in bad: print(b)
sys.exit(1 if bad else 0)
