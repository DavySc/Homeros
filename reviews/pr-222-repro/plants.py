# plants.py FILE [TREE]: each line name~test~file~old~new (or planted.sh's six fields with "test TESTS=x");
# applies in a copy of the built tree, runs that one test (one.mk), restores.
import sys, subprocess, os
tree = sys.argv[2] if len(sys.argv) > 2 else '/tmp/r222p'
env = dict(os.environ, PATH=tree + '/tools-env/bin:' + os.environ['PATH'])
here = os.path.dirname(os.path.abspath(__file__))
for line in open(sys.argv[1], encoding='utf-8'):
    line = line.rstrip('\n')
    if not line or line[0] == '#': continue
    p = line.split('~', 5)
    if len(p) == 6:
        name, tgt, _, f, old, new = p
        if not tgt.startswith('test TESTS='): print('SKIPPED   ', name, '|', tgt); continue
        T = tgt[len('test TESTS='):]
    else: name, T, f, old, new = line.split('~', 4)
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    path = tree + '/' + f
    s = open(path, encoding='utf-8').read()
    if s.count(old) != 1: print('BROKEN', name, s.count(old)); continue
    open(path, 'w', encoding='utf-8').write(s.replace(old, new))
    r = subprocess.run(['make', '-s', '-f', 'Makefile', '-f', here + '/one.mk', 'one', 'T=' + T], cwd=tree, env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL)
    out = (r.stdout + r.stderr).strip().split('\n')
    why = [l for l in out if 'differ' in l or 'CHECK' in l or 'ERROR' in l or 'error' in l or 'wrong' in l]
    print('caught    ' if r.returncode else 'NOT CAUGHT', name, '|', (why[0] if why else out[-1])[:150], flush=True)
    open(path, 'w', encoding='utf-8').write(s)
