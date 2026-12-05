#!/usr/bin/env python3
"""mut.py: each surviving mutant's driver against the tree's on the corpus (every character); texts that differ"""
import subprocess, glob, os, concurrent.futures as cf
files = sorted(glob.glob('/tmp/claude-0/rr/corp/*.org'))
def run(drv):
    out = {}
    for k in range(0, len(files), 500):
        o = subprocess.run([drv, '-o'] + files[k:k + 500], capture_output=True).stdout
        cur = None
        for l in o.split(b'\n'):
            if l.startswith(b'== '): cur = l[3:]; out[cur] = []
            elif cur is not None: out[cur].append(l)
    return out
lines = [l.split('§')[0] for l in open('/tmp/claude-0/rr/mine.txt')]
surv = [i for i, n in enumerate(lines) if any(n[:60] in s and 'NOT CAUGHT' in s for s in open('/tmp/claude-0/rr/surv.log'))]
base = run('rv/drv_san')
def one(i):
    m = run('/tmp/claude-0/sv/p%03d/x' % i)
    d = [k for k in base if base[k] != m.get(k)]
    ex = ''
    if d:
        k = d[0]; j = next(j for j, (a, b) in enumerate(zip(base[k], m[k])) if a != b)
        ex = '%s | tree: %s | mutant: %s' % (k.decode(), base[k][j].decode('utf-8', 'replace')[:60], m[k][j].decode('utf-8', 'replace')[:60])
    return i, len(d), ex
with cf.ThreadPoolExecutor(3) as ex:
    for i, n, e in ex.map(one, surv): print('%2d %-55s differs on %4d of %d texts  %s' % (i, lines[i][:55], n, len(files), e), flush=True)
