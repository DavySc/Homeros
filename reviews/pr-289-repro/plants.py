"""plants.py FILE: each plant of FILE (planted.sh's format) aimed at
src/sql/ora.[ch] and run by `test TESTS=sql`: the text replaced in a copy
of the tree, test_sql built as build.sh builds it and run; caught when the
build is clean and the test fails."""
import os, shutil, subprocess, sys, time
W = '.'
res = []
for line in open(sys.argv[1], encoding='utf-8'):
    p = line.rstrip('\n').split('~')
    if len(p) < 6 or not p[3].startswith('src/sql/ora.') or p[1] != 'test TESTS=sql': continue
    name, f, old, new = p[0], p[3], p[4].replace('¶', '\n'), p[5].replace('¶', '\n')
    T = "/tmp/pr289-plant"
    shutil.rmtree(T, ignore_errors=True); os.makedirs(T)
    for d in ('src/sql', 'src/str', 'src/uni', 'src/date', 'src/tools', 'src/syntax', 'src/text', 'include', 'tests'):
        shutil.copytree(W + '/' + d, T + '/' + d, ignore=shutil.ignore_patterns('g', 'fuzz_*', '*.json'))
    s = open(T + '/' + f).read()
    if s.count(old) != 1: res.append((name, 'TEXT FOUND %d TIMES' % s.count(old))); print(res[-1], flush=True); continue
    open(T + '/' + f, 'w').write(s.replace(old, new))
    b = subprocess.run(['reviews/pr-289-repro/build.sh', T, T + '/t'], capture_output=True, text=True)
    if b.returncode: res.append((name, 'BUILD FAILS: ' + b.stderr[:200])); print(res[-1], flush=True); continue
    while subprocess.run(['pgrep', '-f', 'build/san/test_sql|build/win/test_sql'], capture_output=True).stdout: time.sleep(5)   # never beside make check's
    try:
        r = subprocess.run([T + '/t'], cwd=T, capture_output=True, text=True, timeout=300)
        out = (r.stdout + r.stderr).strip().split('\n')
        res.append((name, ('caught: ' + next((l for l in out if 'CHECK' in l or 'differ' in l and ' 0 differ' not in l or 'Sanitizer' in l), out[-1])[:150]) if r.returncode else 'NOT CAUGHT'))
    except subprocess.TimeoutExpired: res.append((name, 'caught: timeout 300 s'))
    print(res[-1], flush=True)
print('%d plants, %d caught' % (len(res), sum(r[1].startswith('caught') for r in res)))
