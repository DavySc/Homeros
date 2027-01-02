# as pr-332-repro/moved.py, each file read once and only the files the PR changes
import subprocess, sys, re, functools
base, head = sys.argv[1], sys.argv[2]
@functools.lru_cache(None)
def show(r, p):
    try: return subprocess.check_output(['git','show',r+':'+p], stderr=subprocess.DEVNULL).decode('utf-8','surrogateescape')
    except subprocess.CalledProcessError: return None
def fn(s, at):
    name = '?'
    for m in re.finditer(r'^(?![ \t#/*}{])[^\n;]*?\b(\w+)\s*\([^;{]*$', s[:at], re.M): name = m.group(1)
    return name
changed = set(subprocess.check_output(['git','diff','--name-only',base,head]).decode().split())
files = subprocess.check_output(['git','ls-tree','--name-only',head,'tests/plants/']).decode().split()
n = 0
for pf in files:
    for i, l in enumerate(show(head, pf).split('\n'), 1):
        p = l.split('~', 5)
        if len(p) < 6 or l.startswith('#') or p[3] not in changed: continue
        old = p[4].replace('¶', '\n')
        a, b = show(base, p[3]), show(head, p[3])
        if a is None or b is None: continue
        if a.count(old) != 1 or b.count(old) != 1: continue
        n += 1
        fa, fb = fn(a, a.index(old)), fn(b, b.index(old))
        if fa != fb: print('%s:%d %s -> %s  %s' % (pf, i, fa, fb, p[0][:70]))
print(n, 'plants on changed files compared')
