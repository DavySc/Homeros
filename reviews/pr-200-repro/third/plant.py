# plant.py LINES [org|mine]: each planted bug into src/org/org.c, test_org built against the
# sanitizer objects of the checkout and run alone (one at a time, 300 s limit)
import sys, subprocess, os, shlex
R = '/home/claude/mrg'; D = '/home/claude/logs/mut'; os.makedirs(D, exist_ok=True)
line = open('/home/claude/logs/testline.txt').read().strip().replace('$t', 'org')
argv = shlex.split(line)
flags = [a for a in argv[:argv.index('-o')]]
rest = argv[argv.index('-o') + 2:]
src = open(R + '/src/org/org.c', encoding='utf-8').read()
fmt = sys.argv[2] if len(sys.argv) > 2 else 'mine'
for l in open(sys.argv[1], encoding='utf-8').read().split('\n'):
    if not l: continue
    if fmt == 'org':
        p = l.split('~', 5)
        if p[3] != 'src/org/org.c' or not p[1].startswith('test TESTS=org'): print('SKIP', p[0], '|', p[1], p[3], flush=True); continue
        name, old, new = p[0], p[4], p[5]
    else:
        p = l.split('~'); name, old, new = p[0], p[1], (p[2] if len(p) > 2 else '')
    old, new = old.replace('¶', '\n'), new.replace('¶', '\n')
    if src.count(old) != 1: print('NOAPPLY %d' % src.count(old), name, flush=True); continue
    open(D + '/org.c', 'w', encoding='utf-8').write(src.replace(old, new))
    comp = os.environ.get('CC', 'gcc')
    r = subprocess.run([comp] + flags[1:] + ['-I' + R + '/src/org', '-c', '-o', D + '/org.o', D + '/org.c'], cwd=R, capture_output=True)
    if r.returncode: print('NOBUILD', name, r.stderr.decode()[-300:].replace('\n', ' '), flush=True); continue
    o = [D + '/org.o' if x.endswith('/src/org/org.o') else x for x in rest]
    r = subprocess.run(flags + ['-o', D + '/test_org'] + o, cwd=R, capture_output=True)
    if r.returncode: print('NOLINK', name, r.stderr.decode()[-300:], flush=True); continue
    try: r = subprocess.run(['prlimit', '--as=30000000000000', D + '/test_org'], cwd=R, capture_output=True, timeout=300)
    except subprocess.TimeoutExpired: print('caught(hang)', name, flush=True); continue
    print('caught' if r.returncode else 'SURVIVED', name, '|', (r.stdout + r.stderr).decode('utf-8', 'replace').strip().split('\n')[-1][:140], flush=True)
