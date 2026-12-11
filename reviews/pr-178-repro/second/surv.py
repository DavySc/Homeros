#!/usr/bin/env python3
"""surv.py PLANTFILE: each plant not caught by test_org (per mine.log) against org_conform modes (2000 texts, seed 1), sanitizers on"""
import sys, os, subprocess, concurrent.futures as cf
W = '/tmp/claude-0/sv'; os.makedirs(W, exist_ok=True)
srcs = open('rv/srcs').read().split(); rest = [s for s in srcs if s != 'src/org/org.c']
flags = '-std=c17 -D_DEFAULT_SOURCE -Iinclude -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all'.split()
caught = {l[:89].strip() for l in open('/tmp/claude-0/rr/mine.log') if ' caught' in l}
def modes(name):
    if 'cookies' in name or 'tagend' in name or 'item:' in name: return ['', '-f', '-o', '-s']
    return ['-o']
def plant(kl):
    k, line = kl
    name, target, prep, file, old, new = line.rstrip('\n').split('§')
    if name in caught: return name, 'caught by test_org'
    s = open(file).read().replace(old.replace('¶', '\n'), new.replace('¶', '\n'))
    d = os.path.join(W, 'p%03d' % k); os.makedirs(d + '/src/org', exist_ok=True)
    for f in os.listdir('src/org'):
        open(d + '/src/org/' + f, 'wb').write(open('src/org/' + f, 'rb').read() if f != 'org.c' else s.encode())
    p = subprocess.run(['gcc'] + flags + ['-o', d + '/x', 'tests/org_drv.c', d + '/src/org/org.c'] + rest, capture_output=True)
    if p.returncode: return name, 'BUILD FAILED ' + p.stderr[-300:].decode()
    for m in modes(name):
        try: p = subprocess.run(['python3', 'tools/org_conform.py'] + ([m] if m else []) + [d + '/x', '2000', '1'], capture_output=True, env=dict(os.environ, TMPDIR=d), timeout=1500)
        except subprocess.TimeoutExpired: return name, 'caught by %s: timeout' % (m or 'parse')
        if p.returncode: return name, 'caught by %s: %s' % (m or 'parse', (p.stdout.decode('utf-8', 'replace').strip().split('\n') or ['?'])[-1][:70])
    return name, 'NOT CAUGHT by ' + ' '.join(x or 'parse' for x in modes(name))
lines = [l for l in open(sys.argv[1]) if l.strip()]
with cf.ThreadPoolExecutor(3) as ex:
    for name, r in ex.map(plant, enumerate(lines)): print('%-60s %s' % (name[:60], r), flush=True)
print('END')
