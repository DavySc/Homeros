#!/usr/bin/env python3
# One plant at a time in the kept tree /tmp/pl/t: leftovers cleared before each, the plant taken out after;
# prints status, and the lines that say why (a flow's own "file:line: FAIL", a CHECK, a WRONG model).
import subprocess, sys, re, os, shutil, glob, time
T = '/tmp/pl/t'
lines = [l.rstrip('\n') for l in open(sys.argv[1]) if l.strip() and not l.startswith('#')]
out = open(sys.argv[2], 'a')
reps = int(sys.argv[3]) if len(sys.argv) > 3 else 1
def sh(c, **k): return subprocess.run(c, shell=True, cwd=T, executable='/bin/bash', **k)
for l in lines:
    l = re.sub(r'^[^:~]*\.txt:\d+:', '', l)
    name, target, prep, file, old, new = l.split('~', 5)
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    p = os.path.join(T, file); s = open(p).read()
    if s.count(old) != 1: print('BROKEN PLANT', name, file=out, flush=True); continue
    saved = {}
    for f in glob.glob(T + '/design/specs/*.cfg'): saved[f] = open(f).read()
    open(p, 'w').write(s.replace(old, new))
    for r in range(reps):
        sh("pkill -x homeros-clr; pkill -f '[A]pp[.]dll'; rm -rf /var/tmp/flow*")
        t0 = time.time()
        q = sh('. /tmp/env.sh; %s\ntimeout 1500 make -s %s' % (prep or ':', target), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
        why = [x for x in q.stdout.split('\n') if re.search(r': FAIL |CHECK\(|WRONG|deadly signal|AddressSanitizer|runtime error', x) and 'got error' not in x]
        cc = [x for x in q.stdout.split('\n') if re.search(r'\.[ch]:\d+(:\d+)?: (fatal )?(error|warning)|undefined reference|ld returned', x)]
        st = 'NOT CAUGHT' if q.returncode == 0 else 'HANGS' if q.returncode == 124 else 'BUILD BROKEN' if cc else 'caught' if why else 'FAILED OTHERWISE'
        print('%-16s %s | %s | %.0f s | %s' % (st, name[:110], target, time.time() - t0, ' ## '.join(why[:3])[:300] if why or q.returncode == 0 else q.stdout[-300:].replace('\n', ' ')), file=out, flush=True)
    open(p, 'w').write(s)
    for f, c in saved.items():
        if not os.path.exists(f) or open(f).read() != c: open(f, 'w').write(c)
    sh("pkill -x homeros-clr; pkill -f '[A]pp[.]dll'")
