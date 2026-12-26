"""usage: plant.py REPO PLANTS: each plant (planted.sh's format) applied in REPO in place, its target run, the tree restored.
Prints caught / NOT CAUGHT and the first FAIL line."""
import subprocess, sys, os, time
repo = sys.argv[1]
for l in open(sys.argv[2]):
    if not l.strip() or l[0] == '#': continue
    name, target, prep, file, old, new = l.rstrip('\n').split('~', 5)
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    p = os.path.join(repo, file)
    s = open(p).read() if os.path.exists(p) else ''
    if old and s.count(old) != 1: print('BROKEN', name, s.count(old)); continue
    if prep: subprocess.run(prep, shell=True, cwd=repo)
    open(p, 'w').write(s.replace(old, new) if old else s + new)
    t = time.time()
    r = subprocess.run(f'make -s {target}', shell=True, cwd=repo, capture_output=True, text=True)
    why = [x for x in (r.stdout + r.stderr).splitlines() if 'FAIL' in x or 'error' in x or 'outside' in x]
    print('caught    ' if r.returncode else 'NOT CAUGHT', name, f'({time.time() - t:.0f} s)', '|', '; '.join(why[:3])[:300], flush=True)
    subprocess.run('git checkout -q . && git clean -fdq -e build -e homeros', shell=True, cwd=repo)
