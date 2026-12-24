"""Speed without a clock (DESIGN.md's targets need Davy's machine; a shared
runner's clock would raise false alarms): the instructions a key costs in
tests/cost.c, from the key to its frame, reparse included, counted by
Callgrind.  Each step has a limit in tests/cost-limits.txt.  Over it fails;
so does under half of it, as a limit that far off would let the gain be
lost again.  A step whose frames allocate fails too (CLAUDE.md: no
allocation in the redraw path after first use).  The limits are about a
tenth over what was measured, far more than the runs differ.

usage: cost.py PROGRAM"""
import glob, re, subprocess, sys, tempfile

C = ''.join(f"/* number {i} */\nstatic int value_{i}(int a, const char *s)\n{{\n\tif (a > {i} && s[a] == 'x') return a * {i};   // {i}\n"
            f'\treturn printf("%d %s\\n", a, s);\n}}\n\n' for i in range(500))
SQL = ''.join(f"-- value_{i}\nselect a.id, a.name, sum(b.total) as total_{i}\nfrom dbo.accounts as a\n    join dbo.orders as b on b.account_id = a.id\n"
              f"where a.id > {i} and a.name like N'x%'\ngroup by a.id, a.name;\n\n" for i in range(500))
with tempfile.TemporaryDirectory() as d:
    for ext, text in ('c', C), ('sql', SQL), ('txt', C * 100): open(f'{d}/a.{ext}', 'w').write(text)
    # its own state directory: a journal the last run left would be recovered; no git, no language server
    p = subprocess.run(['/usr/bin/valgrind', '-q', '--tool=callgrind', f'--callgrind-out-file={d}/out', sys.argv[1], d],
                       env={'XDG_STATE_HOME': d, 'HOME': d, 'PATH': '/nonexistent'}, stderr=subprocess.PIPE, text=True, timeout=600)
    if p.returncode: sys.exit(f'cost: FAIL exit {p.returncode}\n{p.stderr}')
    total = {}
    for f in glob.glob(d + '/out.*'):
        s = open(f).read()
        if m := re.search(r'^desc: Trigger: Client Request: (.*)$', s, re.M): total[m[1]] = int(re.search(r'^totals: (\d+)', s, re.M)[1])
got = [(n, total[n] / int(keys) / 1e6, int(a)) for n, keys, a in map(str.split, p.stderr.splitlines())]
limit = {n: float(v) for n, v in (l.rsplit(None, 1) for l in open('tests/cost-limits.txt') if l.strip() and l[0] != '#')}
bad = [f'{n} is in one of tests/cost.c and tests/cost-limits.txt only' for n in sorted(limit.keys() ^ {g[0] for g in got})]
for n, v, a in got:
    m = limit.get(n, 0)
    print(f'cost: {n}: {v:.2f} million instructions a key (limit {m:g})')
    if v > m: bad.append(f'{n} costs {v:.2f} million instructions a key, limit {m:g}')
    if v < m / 2: bad.append(f'{n} costs {v:.2f} million instructions a key: lower its limit {m:g}')
    if a and not n == 'start': bad.append(f'{n}: {a} allocations while drawing')
for b in bad: print('cost: FAIL ' + b)
sys.exit(1 if bad else 0)
