# plant.py FILE-OF-PLANTS [T]: each line name~file~old~new (¶ newline); applies in /tmp/r209p, runs test T, restores
import sys, subprocess, shutil, os
T = sys.argv[2] if len(sys.argv) > 2 else 'core_diag'
env = dict(os.environ, PATH='/tmp/r209/tools-env/bin:' + os.environ['PATH'])
for line in open(sys.argv[1], encoding='utf-8'):
    line = line.rstrip('\n')
    if not line or line[0] == '#': continue
    p = line.split('~')
    if len(p) == 6: name, _, _, f, old, new = p
    else: name, f, old, new = p
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    path = '/tmp/r209p/' + f
    s = open(path, encoding='utf-8').read()
    if s.count(old) != 1: print('BROKEN', name, s.count(old)); continue
    open(path, 'w', encoding='utf-8').write(s.replace(old, new))
    r = subprocess.run(['make', '-s', '-f', 'Makefile', '-f', '/tmp/rp/one.mk', 'one', 'T=' + T], cwd='/tmp/r209p', env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    out = (r.stdout + r.stderr).strip().split('\n')
    why = [l for l in out if 'differ' in l or 'CHECK' in l or 'ERROR' in l or 'error' in l]
    print('caught    ' if r.returncode else 'NOT CAUGHT', name, '|', (why[0] if why else out[-1])[:150], flush=True)
    open(path, 'w', encoding='utf-8').write(s)
