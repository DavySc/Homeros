#!/usr/bin/env python3
# pl.py NAME FILE OLD NEW: plants NEW for OLD (must occur once) in FILE under design/proofs/c, runs `lake build`, says green or red, puts the file back
import subprocess, sys, os, time
name, f, old, new = sys.argv[1:5]
os.chdir('/home/claude/Homeros/design/proofs/c')
s = open(f).read()
assert s.count(old) == 1, (name, s.count(old))
open(f, 'w').write(s.replace(old, new))
t = time.time()
r = subprocess.run(['lake', 'build'], capture_output=True, text=True)
errs = [l for l in r.stdout.splitlines() if l.startswith('error')]
open(f, 'w').write(s)
print(f"{name}: {'GREEN (not caught)' if r.returncode == 0 else 'red (caught)'} in {time.time()-t:.0f}s; {errs[0][:230] if errs else ''}", flush=True)
