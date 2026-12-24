# sigrun.py LINES FILES...: org_struct's answer (sig.c) for every command at every position,
# the head against each variant in LINES; prints how many calls differ
import sys, subprocess, os, shlex
R = '/home/claude/mrg'; D = '/home/claude/logs/sig'; os.makedirs(D, exist_ok=True)
argv = shlex.split(open('/home/claude/logs/testline.txt').read().strip().replace('$t', 'org'))
flags = argv[:argv.index('-o')]; rest = [x for x in argv[argv.index('-o') + 2:] if not x.endswith('test_org.c')]
src = open(R + '/src/org/org.c', encoding='utf-8').read()
def build(text, tag):
    open(D + '/org.c', 'w', encoding='utf-8').write(text)
    subprocess.run(flags + ['-I' + R + '/src/org', '-c', '-o', D + '/org.o', D + '/org.c'], cwd=R, check=True)
    o = [D + '/org.o' if x.endswith('/src/org/org.o') else x for x in rest]
    subprocess.run(flags + ['-o', D + '/sig' + tag, '/home/claude/pr/reviews/pr-200-repro/sig.c'] + o, cwd=R, check=True)
    r = subprocess.run([D + '/sig' + tag] + sys.argv[2:], capture_output=True)
    return r.returncode, r.stdout.decode().split('\n'), r.stderr.decode()[-300:]
rc, base, err = build(src, 'base'); print('head: rc', rc, len(base), 'calls', err, flush=True)
for l in open(sys.argv[1], encoding='utf-8').read().split('\n'):
    if not l: continue
    p = l.split('~'); old, new = p[1].replace('¶', '\n'), p[2].replace('¶', '\n')
    assert src.count(old) == 1, p[0]
    rc, got, err = build(src.replace(old, new), 'v')
    d = [b for a, b in zip(got, base) if a != b]
    print('%-45s rc %d differs on %d of %d calls; first: %s %s' % (p[0], rc, len(d) + abs(len(got) - len(base)), len(base), ' | '.join(' '.join(x.split('/')[-1].split()[:3]) for x in d[:3]), err.replace('\n', ' ')[:200]), flush=True)
