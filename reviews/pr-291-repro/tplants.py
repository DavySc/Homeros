#!/usr/bin/env python3
"""Review of PR 291: plants that need the whole build. In the built copy (tree/), applies each plant of LIST whose name
matches PATTERN, runs make -s TARGET (the plant's own, or the one given), and puts the file back.
usage: tplants.py LIST PATTERN [TARGET...]"""
import sys, os, re, subprocess
T = os.environ['TREE']; os.chdir(T)   # a built copy of the repository (cp -a after make test)
os.environ['PATH'] = T + '/tools-env/bin:' + os.environ['PATH']
for line in open(sys.argv[1], encoding='utf-8'):
    if line.startswith('#') or not line.strip(): continue
    name, target, prep, file, old, new = line.rstrip('\n').split('~', 5)
    if not re.search(sys.argv[2], name): continue
    targets = sys.argv[3:] or [target]
    s = open(file).read(); old = old.replace('¶', '\n'); new = new.replace('¶', '\n')
    if s.count(old) != 1: print(f'BROKEN        {name}', flush=True); continue
    open(file, 'w').write(s.replace(old, new))
    try:
        for t in targets:
            r = subprocess.run('make -s ' + t, shell=True, capture_output=True, text=True, stdin=subprocess.DEVNULL)
            out = (r.stdout + r.stderr).splitlines()
            why = next((l for l in out if re.search(r'CHECK\(|FAIL|ERROR|runtime error|Step Out: event', l)), out[-1] if out else '?')
            print((f'NOT CAUGHT    {name}   (make {t})' if r.returncode == 0 else f'caught        {name}   (make {t}): {why[:140]}'), flush=True)
    finally:
        open(file, 'w').write(s)
