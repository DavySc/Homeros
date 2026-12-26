#!/usr/bin/env python3
# usage: plants.py WORKTREE PLANTS.txt : each plant applied in place, its make target run (an incremental build), then reverted.
# Same judgment as tools/planted.sh's: the target must fail and say CHECK( or N differ.
import sys, subprocess, os, re
W, L = sys.argv[1], sys.argv[2]
env = dict(os.environ, PATH='/usr/bin:/bin:/home/claude/tools-env/bin:' + os.environ['PATH'])
for line in open(L):
    line = line.rstrip('\n')
    if not line or line[0] == '#': continue
    name, target, prep, f, old, new = line.split('~', 5)
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    p = os.path.join(W, f); s = open(p).read()
    if s.count(old) != 1: print('BROKEN PLANT', name, flush=True); continue
    open(p, 'w').write(s.replace(old, new))
    try:
        r = subprocess.run('make -s ' + target, shell=True, cwd=W, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
        out = r.stdout + r.stderr
        why = [l for l in out.split('\n') if re.search(r'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|FAIL|deadly signal|ERROR: AddressSanitizer|runtime error', l)]
        cc = re.search(r'\.[ch]:[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|undefined reference', out)
        print(('caught       ' if r.returncode and why and not cc else 'BUILD BROKE  ' if cc else 'NOT CAUGHT   ' if not r.returncode else 'FAILED OTHERWISE ') + name + ((' | ' + why[0][:120]) if why else ''), flush=True)
    finally:
        open(p, 'w').write(s)
