#!/usr/bin/env python3
"""plants.py TREE FILE...: each plant line of FILEs (tools/planted.sh's format), applied in TREE
(a cp -a of a built tree), its check run there, the file put back.  Says CAUGHT, MISSED or
BROKEN (does not compile).  Fast stand-ins for the checks: one test (PR 222's one.mk), the Wine
editor step, the window's Wine check, one spec."""
import subprocess, sys, os
tree = sys.argv[1]
def run(cmd):
    r = subprocess.run(cmd, shell=True, cwd=tree, capture_output=True, text=True, timeout=1500)
    return r.returncode, (r.stdout + r.stderr)
for f in sys.argv[2:]:
    for line in open(f):
        line = line.rstrip('\n')
        if not line or line.startswith('#'): continue
        name, target, pre, path, old, new = line.split('~', 5)
        old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
        p = os.path.join(tree, path)
        src = open(p).read()
        if src.count(old) != 1:
            print(f'STRANDED ({src.count(old)} places) {name}'); continue
        open(p, 'w').write(src.replace(old, new))
        if target.startswith('test TESTS='):
            cmd = 'make -s -f Makefile -f reviews/pr-222-repro/one.mk one T=' + target.split('=')[1]
        elif target == 'win WIN=debug STEP=editor': cmd = 'STEP=editor bash src/debug/check.sh'
        elif target == 'win WIN=win': cmd = 'bash src/win/check.sh'
        elif target == 'specs':
            cfg = os.path.basename(path); spec = cfg.split('_')[0] + '.tla'
            cmd = '! (cd design/specs && tlc -deadlock -metadir /tmp/st234 -config %s %s | grep -q "No error has been found") && echo "%s FAIL: violated"; test $? = 1' % (cfg, spec, cfg)
        else: cmd = 'make -s ' + target
        try: rc, out = run(cmd)
        except subprocess.TimeoutExpired: rc, out = 1, 'TIMEOUT'
        open(p, 'w').write(src)
        first = next((l for l in out.splitlines() if 'error' in l or 'FAIL' in l or 'CHECK' in l or 'violated' in l), '')
        verdict = 'MISSED' if rc == 0 else 'BROKEN' if 'error:' in out and 'FAIL' not in out else 'CAUGHT'
        print(f'{verdict} {name}\n    {first[:200]}', flush=True)
