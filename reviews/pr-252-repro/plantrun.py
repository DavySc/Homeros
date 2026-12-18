#!/usr/bin/env python3
"""plantrun.py <worktree> <plants file>...: each 'test TESTS=<t>' plant on a src/ .c file, applied to a copy of
that file, linked against the worktree's sanitizer objects and run (timeout 300 s).  Lighter than tools/planted.sh
(no copy of the tree, no pty tail); the plant must make the unit test fail."""
import subprocess, sys, os, re, tempfile
wt = sys.argv[1]
os.chdir(wt)
def linkcmd(t):
    out = subprocess.run(['make', '-n', 'test', 'TESTS=' + t], capture_output=True, text=True).stdout
    l = [x for x in out.splitlines() if x.startswith('for t in')][0]
    l = re.sub(r'^for t in [^;]*; do ', '', l); l = re.sub(r' \|\| exit 1;.*', '', l)
    return l.replace('$t', t)
bad = 0
for pf in sys.argv[2:]:
    for line in open(pf):
        line = line.rstrip('\n')
        if not line or line.startswith('#'): continue
        name, target, prep, file, old, new = line.split('~')
        m = re.fullmatch(r'test TESTS=(\w+)', target)
        if not m or not file.startswith('src/') or prep:
            print('SKIPPED       ' + name + '   (' + target + ')'); continue
        t = m.group(1)
        s = open(file).read(); old = old.replace('¶', '\n'); new = new.replace('¶', '\n')
        if s.count(old) != 1: print('BROKEN PLANT  ' + name); bad = 1; continue
        d = tempfile.mkdtemp()
        src = os.path.join(d, os.path.basename(file)); open(src, 'w').write(s.replace(old, new))
        exe = os.path.join(d, 't')
        cmd = linkcmd(t).replace('-o build/san/test_' + t, '-o ' + exe).replace('build/san/o/' + file[:-2] + '.o', '-I' + os.path.dirname(file) + ' ' + src)
        r = subprocess.run(cmd, shell=True, capture_output=True, text=True)
        if r.returncode: print('BUILD FAILS   ' + name + ': ' + r.stderr.strip().splitlines()[0][:150]); bad = 1; continue
        try:
            r = subprocess.run(['timeout', '300', exe], capture_output=True, text=True, errors='replace')
            why = [x for x in (r.stdout + r.stderr).splitlines() if re.search(r'CHECK\(|ERROR|runtime error', x)]
            if r.returncode == 0: print('NOT CAUGHT    ' + name); bad = 1
            else: print('caught        ' + name + ': ' + (why[0][:110] if why else 'rc %d' % r.returncode))
        finally:
            subprocess.run(['rm', '-rf', d])
        sys.stdout.flush()
sys.exit(bad)
