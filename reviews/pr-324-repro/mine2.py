#!/usr/bin/env python3
# For my plants the recorded traces did not catch: (a) does `make conform` (seed 1) catch it?  (Neovim's answers cached by
# seed1.py)  (b) do my own cases see it?  (the planted driver against the PR's driver on the cases Neovim agreed on)
# usage: mine2.py WORKTREE NAME...
import subprocess, sys, os, json, random, importlib.util
sys.argv_keep = sys.argv; W = sys.argv[1]; names = sys.argv[2:]
sys.argv = ['mine.py', W, 'check']
src = open('mine.py').read().split('check = ')[0]
ns = {}; exec(src, ns); M = ns['M']
P = '/home/claude/pr/tools/conform.py'
g = {'__name__': 'conform', '__file__': P}; exec(compile(open(P).read().rsplit('\nmain()', 1)[0], P, 'exec'), g)
g['CODES'].update({'<C-%s>' % chr(c + 96): c for c in range(1, 27) if '<C-%s>' % chr(c + 96) not in g['CODES']}, **{'<C-@>': 0})
from concurrent.futures import ThreadPoolExecutor
SETS = {'K': ['chg', 'chg100'], 'N1': ['chg'], 'N2': ['gi'], 'N4': ['keys'], 'N6': ['zz'], 'N9': ['zz'], 'N7': ['gn'], 'S': ['gn', 'gn2'], 'O2': ['put'], 'O3': ['put'], 'O5': ['put'],
        'O6': ['keys'], 'O8': ['chg'], 'O9': ['chg'], 'O11': ['chg'], 'E': ['keys']}
def cases(n):
    c = json.load(open('cases-%s.json' % n))
    return random.Random(7).sample(c, 1500) if len(c) > 1500 else c
def run(drv, cs):
    with ThreadPoolExecutor(4) as x: return list(x.map(lambda c: g['ours'](drv, c), cs))
ref = {}
env = dict(os.environ, PATH='/usr/bin:/bin:/home/claude/tools-env/bin:' + os.environ['PATH'])
for name, f, old, new in M:
    k = name.split()[0]
    if k not in names: continue
    p = os.path.join(W, f); s = open(p).read()
    open(p, 'w').write(s.replace(old, new))
    try:
        b = subprocess.run('make -s -j4 build/san/conform_drv', shell=True, cwd=W, env=env, capture_output=True, text=True)
        if b.returncode: print(name, '| BUILD FAILED'); continue
        r = subprocess.run(['python3', 'seed1.py', W + '/build/san/conform_drv'], capture_output=True, text=True, env=env)
        sets = SETS.get(k) or SETS[k[0]]
        nd = nt = 0; ex = ''
        for n in sets:
            cs = cases(n)
            if n not in ref: ref[n] = run('./drv-pr', cs)
            for c, a, b2 in zip(cs, ref[n], run(W + '/build/san/conform_drv', cs)):
                nt += 1
                if a != b2:
                    nd += 1
                    if not ex: ex = ''.join(c['keys'])
        print('%s | make conform seed 1: %s | my cases (%s): %d of %d change%s' % (name, r.stdout.strip() or r.stderr[-200:], '+'.join(sets), nd, nt, ', e.g. ' + ex if ex else ''), flush=True)
    finally:
        open(p, 'w').write(s)
