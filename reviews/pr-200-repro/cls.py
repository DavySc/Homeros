import subprocess, os, sys, glob
S = 'SCRATCH'; R = 'REPO'
flags = open(S + '/flags.txt').read().split(); objs = open(S + '/objs.txt').read().split()
src = open(R + '/src/org/org.c').read()
plants = dict((l.split('~')[0], l.split('~')) for l in open(S + '/mut/' + sys.argv[1], encoding='utf-8').read().split('\n') if l)
files = sorted(glob.glob(os.environ['FILES'])) if os.environ.get('FILES') else sorted(glob.glob(S + '/every/texts/*.org')) + sorted(glob.glob(S + '/corpus/*.org'))
basef = os.environ.get('BASE', S + '/cls/base.txt')
base = open(basef).read().split('\n')
for name in [l for l in open(S + '/cls/' + sys.argv[2]).read().split('\n') if l]:
    p = plants[name]; d = S + '/cls/w'; os.makedirs(d, exist_ok=True)
    open(d + '/org.c', 'w').write(src.replace(p[1].replace('¶', '\n'), (p[2] if len(p) > 2 else '').replace('¶', '\n')))
    subprocess.run(flags + ['-I' + R + '/src/org', '-c', '-o', d + '/org.o', d + '/org.c'], cwd=R, check=True)
    o = [d + '/org.o' if x.endswith('/src/org/org.o') else x for x in objs]
    subprocess.run(flags + ['-o', d + '/sig', S + '/cls/sig.c'] + o, cwd=R, check=True)
    r = subprocess.run([d + '/sig'] + files, capture_output=True, cwd=S + '/cls')
    got = r.stdout.decode().split('\n')
    diff = [b for a, b in zip(got, base) if a != b]
    print('%-45s rc %d  differs on %d of %d calls; first: %s' % (name, r.returncode, len(diff) + abs(len(got) - len(base)), len(base), ' | '.join(' '.join(x.replace(S + '/', '').split()[:3]) for x in diff[:3])), flush=True)
