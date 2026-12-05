#!/usr/bin/env python3
"""plants2.py PLANTFILE: tests/plants lines; test plants run test_org, org-conform plants run all five modes (2000 texts, seed 1; -t 500)"""
import sys, os, subprocess, concurrent.futures as cf
W = '/tmp/claude-0/p2'; os.makedirs(W, exist_ok=True)
srcs = open('rv/srcs').read().split(); rest = [s for s in srcs if s != 'src/org/org.c']
flags = '-std=c17 -D_DEFAULT_SOURCE -Iinclude -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all'.split()
def plant(kl):
    k, line = kl
    name, target, prep, file, old, new = line.rstrip('\n').split('~', 5)
    s = open(file).read(); old = old.replace('¶', '\n')
    if s.count(old) != 1: return name, 'BROKEN'
    d = os.path.join(W, 'p%03d' % k); os.makedirs(d + '/src/org', exist_ok=True)
    for f in os.listdir('src/org'):
        open(d + '/src/org/' + f, 'wb').write(open('src/org/' + f, 'rb').read() if f != 'org.c' else s.replace(old, new.replace('¶', '\n')).encode())
    t = target.startswith('test')
    p = subprocess.run(['gcc'] + flags + ['-o', d + '/x', 'tests/test_org.c' if t else 'tests/org_drv.c', d + '/src/org/org.c'] + rest, capture_output=True)
    if p.returncode: return name, 'BUILD FAILED ' + p.stderr[-300:].decode()
    if t:
        try: p = subprocess.run([d + '/x'], capture_output=True, timeout=600)
        except subprocess.TimeoutExpired: return name, 'caught: never ends'
        out = (p.stdout + p.stderr).decode('utf-8', 'replace').strip().split('\n')
        hit = [l for l in out if 'CHECK(' in l or 'ERROR' in l]
        return name, ('caught: ' + (hit[0] if hit else out[-1])[:80]) if p.returncode else 'NOT CAUGHT'
    for m in ['', '-f', '-t', '-s', '-o']:
        p = subprocess.run(['python3', 'tools/org_conform.py'] + ([m] if m else []) + [d + '/x', '500' if m == '-t' else '2000', '1'], capture_output=True, env=dict(os.environ, TMPDIR=d))
        if p.returncode: return name, 'caught by %s: %s' % (m or 'parse', (p.stdout.decode('utf-8', 'replace').strip().split('\n') or ['?'])[-1][:70])
    return name, 'NOT CAUGHT by any mode'
lines = [l for l in open(sys.argv[1]) if l.strip() and not l.startswith('#')]
with cf.ThreadPoolExecutor(3) as ex:
    for name, r in ex.map(plant, enumerate(lines)): print('%-75s %s' % (name[:75], r), flush=True)
