#!/usr/bin/env python3
# pc.py NAME FILE OLD NEW: plants NEW for OLD (once) in a C FILE, makes the syntax trees again (export.py), runs `lake build`, says green or red, puts all back
import subprocess, sys, os, time
name, f, old, new = sys.argv[1:5]
os.chdir('/home/claude/Homeros')
s = open(f).read()
assert s.count(old) == 1, (name, s.count(old))
open(f, 'w').write(s.replace(old, new))
try:
    e = subprocess.run(['python3', 'design/proofs/c/export.py', '/home/claude/front'], capture_output=True, text=True)
    ch = subprocess.run(['git', 'diff', '--stat', '--', 'design/proofs/c/c/csyntax'], capture_output=True, text=True).stdout.strip().splitlines()
    t = time.time()
    r = subprocess.run(['lake', 'build'], capture_output=True, text=True, cwd='design/proofs/c')
    errs = [l for l in r.stdout.splitlines() if l.startswith('error')]
    bad = [l.split('Building ')[1].split(' ')[0] for l in r.stdout.splitlines() if l.startswith('✖')]
    print(f"{name}: export {'ok' if e.returncode == 0 else 'FAILED ' + e.stderr[-200:]}, trees changed: {ch[-1].strip() if ch else 'none'}; {'GREEN (not caught)' if r.returncode == 0 else 'red (caught)'} in {time.time()-t:.0f}s; fails in {bad}; {errs[0][:160] if errs else ''}", flush=True)
finally:
    subprocess.run(['git', 'checkout', '-q', '--', f, 'design/proofs/c/c'])
