#!/usr/bin/env python3
"""ask.py DRIVER MODE FILE...: Org and the driver at each position, each position in a fresh Emacs (timeout 60 s).
MODE at: the position in FILE.at; MODE all: every character.  Prints the differing ones."""
import subprocess, sys, shutil, os, tempfile, concurrent.futures as cf
drv, mode = sys.argv[1], sys.argv[2]
def one(job):
    f, p = job
    d = tempfile.mkdtemp(dir='/tmp/claude-0/rr'); q = os.path.join(d, 'q.org')
    shutil.copy(f, q); open(q + '.cmd', 'w').write(str(p))
    try: a = subprocess.run(['emacs', '-Q', '--batch', '-l', 'tools/org_open.el', q], capture_output=True, stdin=subprocess.DEVNULL, timeout=60, env=dict(os.environ, TZ='UTC')).stdout.split(b'\n', 1)[1].strip()
    except subprocess.TimeoutExpired: a = b'TIMEOUT'
    c = subprocess.run([drv, '-o', q], capture_output=True).stdout.split(b'\n', 1)[1].strip()
    shutil.rmtree(d)
    return f, p, a, c
jobs = []
for f in sys.argv[3:]:
    b = open(f, 'rb').read()
    if mode == 'at': jobs.append((f, int(open(f + '.at').read())))
    elif mode == 'cmd': jobs += [(f, int(x)) for x in open(f + '.cmd').read().split()]
    else: jobs += [(f, p) for p in range(len(b) + 1) if p == len(b) or (b[p] & 0xc0) != 0x80]
bad = 0
with cf.ThreadPoolExecutor(4) as ex:
    for f, p, a, c in ex.map(one, jobs):
        if a != c: bad += 1; print(os.path.basename(f), p, '| Org:', a.decode('utf-8', 'replace')[:100], '| ours:', c.decode('utf-8', 'replace')[:100])
        elif mode == 'at': print(os.path.basename(f), 'same:', a.decode('utf-8', 'replace')[:80])
print(bad, 'of', len(jobs), 'positions differ')
