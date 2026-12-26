#!/usr/bin/env python3
# usage: run.py NAME FILE OLD NEW [FILE OLD NEW ...] -- cfg...
# copies design/specs (without states/) to a new directory, replaces OLD by NEW
# (each must occur once) and runs check.sh on the given configs
import sys, shutil, subprocess, tempfile, os
a = sys.argv[1:]; name = a[0]; i = a.index('--'); ed = a[1:i]; cfgs = a[i+1:]
src = os.environ.get('SPECS', 'design/specs')
d = tempfile.mkdtemp(prefix=name + '-', dir=os.environ.get('TMPDIR', '/tmp'))
d = shutil.copytree(src, d + '/specs', ignore=shutil.ignore_patterns('states'))
for f, old, new in zip(ed[0::3], ed[1::3], ed[2::3]):
    s = open(d + '/' + f).read()
    assert s.count(old) == 1, (f, old, s.count(old))
    open(d + '/' + f, 'w').write(s.replace(old, new))
r = subprocess.run(['bash', d + '/check.sh'] + cfgs, capture_output=True, text=True)
print('== %s (exit %d)' % (name, r.returncode)); print(r.stdout.rstrip())
