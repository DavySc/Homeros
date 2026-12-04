import subprocess, pickle, os, sys
from cache import dirs, split
want = pickle.load(open('/home/claude/w203/pl/want.pkl', 'rb'))
def diff(drv):
    bad = []
    for k in range(0, len(dirs), 500):
        c = subprocess.run([drv] + dirs[k:k+500], capture_output=True)
        got = split(c.stdout)
        if c.returncode: bad.append('CRASH rc=%d %s' % (c.returncode, c.stderr.decode(errors='replace')[-200:].replace('\n', ' ')))
        for d in dirs[k:k+500]:
            n = os.path.basename(d)
            w, g = want.get(n), got.get(n)
            w, g = w and w.rstrip('\n'), g and g.rstrip('\n')
            if w != g and not (w and g and w.startswith('!error') and g.startswith('!error')): bad.append(n)
    return bad
if __name__ == '__main__':
    b = diff(sys.argv[1]); print(len(b), b[:100])
