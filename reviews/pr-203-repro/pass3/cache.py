# Org's answers for all crafted dirs, once
import subprocess, os, glob, pickle, sys
env = dict(os.environ, TZ='UTC', PATH='/home/claude/Homeros/tools-env/bin:' + os.environ['PATH'])
def split(out):
    cases, name, buf = {}, None, []
    for line in out.decode('utf-8', 'replace').split('\n'):
        if line.startswith('== '):
            if name is not None: cases[name] = '\n'.join(buf)
            name, buf = line[3:], []
        else: buf.append(line)
    if name is not None: cases[name] = '\n'.join(buf)
    return cases
dirs = sorted([d for d in glob.glob('/home/claude/w203/p3/k*') + glob.glob('/home/claude/w203/p3b/[hfglaz]*') if os.path.isdir(d)] +
              glob.glob('/home/claude/x203/reviews/pr-203-repro/pass2/crafted/*') + glob.glob('/home/claude/x203/reviews/pr-203-repro/crafted/*'))
if __name__ == '__main__':
    want = {}
    for k in range(0, len(dirs), 200):
        el = subprocess.run(['emacs', '-Q', '--batch', '-l', '/home/claude/x203/tools/org_agenda.el'] + dirs[k:k+200], capture_output=True, env=env, timeout=900)
        want.update(split(el.stdout))
    pickle.dump(want, open('want.pkl', 'wb'))
    print(len(dirs), len(want))
