#!/usr/bin/env python3
# pd.py NAME (FILE OLD NEW)...: plants every NEW for OLD (each once; C under src/, Lean under design/proofs/c/), makes the trees again, `lake build`, says where it fails, puts all back
import subprocess, sys, os, time
name = sys.argv[1]; tr = sys.argv[2:]
os.chdir('/home/claude/Homeros')
keep = {}
for i in range(0, len(tr), 3):
    f, old, new = tr[i:i+3]
    s = keep.setdefault(f, open(f).read()); cur = open(f).read()
    assert cur.count(old) == 1, (name, f, cur.count(old))
    open(f, 'w').write(cur.replace(old, new))
try:
    e = subprocess.run(['python3', 'design/proofs/c/export.py', '/home/claude/front'], capture_output=True, text=True)
    t = time.time()
    r = subprocess.run(['lake', 'build'], capture_output=True, text=True, cwd='design/proofs/c')
    errs = [l for l in r.stdout.splitlines() if l.startswith('error')]
    bad = [l.split('Building ')[1].split(' ')[0] for l in r.stdout.splitlines() if l.startswith('✖')]
    print(f"{name}: export {'ok' if e.returncode == 0 else 'FAILED'}; {'GREEN (not caught)' if r.returncode == 0 else 'red (caught)'} in {time.time()-t:.0f}s; fails in {bad}; {' | '.join(x[:200] for x in errs[:2])}", flush=True)
finally:
    for f, s in keep.items(): open(f, 'w').write(s)
    subprocess.run(['git', 'checkout', '-q', '--', 'design/proofs/c/c'])
