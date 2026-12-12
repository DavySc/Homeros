#!/usr/bin/env python3
"""prun.py TREE plants.txt: each plant applied to TREE (which holds built san objects), its test
built with the Makefile's own line and run; prints caught / NOT caught.  Restores the file."""
import subprocess, sys, os
tree, plants = sys.argv[1], sys.argv[2]
os.chdir(tree)
def sh(c, t=900):
    try: return subprocess.run(c, shell=True, capture_output=True, text=True, timeout=t)
    except subprocess.TimeoutExpired: return None
for l in open(plants, encoding='utf-8'):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    name, target, pre, fn, old, new = l.split('~', 5)
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    t = target.split('TESTS=')[1]
    src = open(fn, encoding='utf-8').read()
    if src.count(old) != 1: print('DOES NOT APPLY (%d): %s' % (src.count(old), name), flush=True); continue
    open(fn, 'w', encoding='utf-8').write(src.replace(old, new))
    try:
        r = sh('make -s san-objs')
        if r is None or r.returncode: print('caught (does not compile): ' + name, flush=True); continue
        line = sh("make -n test TESTS=%s | grep -m1 '^for t in %s' | sed 's/^for t in %s; do //; s/ || exit 1; .*$//'" % (t, t, t)).stdout.strip()
        r = sh('t=%s; %s' % (t, line))
        if r is None or r.returncode: print('caught (test does not compile): ' + name, flush=True); continue
        r = sh('./build/san/test_%s' % t, 300)
        if r is None: print('caught (hang, 300 s): ' + name, flush=True)
        elif r.returncode: print('caught: %s | %s' % (name, " ".join(x for x in r.stderr.split("\n") if "CHECK" in x)[:200]), flush=True)
        else: print('NOT caught: ' + name, flush=True)
    finally:
        open(fn, 'w', encoding='utf-8').write(src)
sh('make -s san-objs')
