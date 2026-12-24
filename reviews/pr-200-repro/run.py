import sys, subprocess, os
S = 'SCRATCH'
R = 'REPO'
flags = open(S + '/flags.txt').read().split(); objs = open(S + '/objs.txt').read().split()
env = dict(os.environ, PATH=R + '/tools-env/bin:' + os.environ['PATH'], TZ='UTC')
src = open(R + '/src/org/org.c').read()
lines = [l for l in open(sys.argv[1], encoding='utf-8').read().split('\n') if l]
k0, kn = int(sys.argv[2]), int(sys.argv[3]); d = S + '/mut/w%d' % k0; os.makedirs(d, exist_ok=True)
for li, l in enumerate(lines):
    if li % kn != k0: continue
    p = l.split('~'); name, old, new = p[0], p[1].replace('¶', '\n'), (p[2] if len(p) > 2 else '').replace('¶', '\n')
    if src.count(old) != 1: print('NOAPPLY %d' % src.count(old), name, flush=True); continue
    open(d + '/org.c', 'w').write(src.replace(old, new))
    r = subprocess.run(flags + ['-I' + R + '/src/org', '-c', '-o', d + '/org.o', d + '/org.c'], cwd=R, capture_output=True)
    if r.returncode: print('NOBUILD', name, r.stderr.decode()[-300:].replace('\n', ' '), flush=True); continue
    o = [d + '/org.o' if x.endswith('/src/org/org.o') else x for x in objs]
    r = subprocess.run(flags + ['-o', d + '/test_org', 'tests/test_org.c'] + o, cwd=R, capture_output=True)
    if r.returncode: print('NOLINK', name, r.stderr.decode()[-300:], flush=True); continue
    try: r = subprocess.run([d + '/test_org'], cwd=R, capture_output=True, timeout=300)
    except subprocess.TimeoutExpired: print('caught(test_org hang)', name, flush=True); continue
    if r.returncode: print('caught(test_org)', name, '|', (r.stdout + r.stderr).decode('utf-8', 'replace').strip().split('\n')[-1][:120], flush=True); continue
    subprocess.run(flags + ['-o', d + '/org_drv', 'tests/org_drv.c'] + o, cwd=R, capture_output=True)
    try: r = subprocess.run(['python3', 'tools/org_conform.py', '-t', d + '/org_drv', '500', '1'], cwd=R, capture_output=True, env=env, timeout=900)
    except subprocess.TimeoutExpired: print('caught(conform hang)', name, flush=True); continue
    print('caught(conform only)' if r.returncode else 'SURVIVED', name, '|', r.stdout.decode('utf-8', 'replace').strip().split('\n')[-1][:100], flush=True)
