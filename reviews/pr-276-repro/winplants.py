# Each plant of the files given, applied to the tree in turn: src/tty/check.sh
# must fail with it (on Windows, CI's runner; under Wine with check.sh's wine)
import subprocess, sys, os
sh = os.environ.get('BASH_EXE', 'bash')   # on Windows, python finds WSL's bash first
miss = 0
assert subprocess.run([sh, 'src/tty/check.sh']).returncode == 0, 'the unplanted tree fails'
for path in sys.argv[1:]:
    for l in open(path, encoding='utf-8'):
        if not l.strip() or l.startswith('#') or 'WIN=tty' not in l: continue
        p = l.rstrip('\n').split('~', 5)
        a, b = p[4].replace('\u00b6', '\n'), p[5].replace('\u00b6', '\n')
        t = open(p[3], encoding='utf-8', newline='').read()
        if t.count(a) != 1: print('STALE', p[0], flush=True); continue
        open(p[3], 'w', encoding='utf-8', newline='').write(t.replace(a, b))
        try:
            r = subprocess.run([sh, 'src/tty/check.sh'], capture_output=True, timeout=400).returncode
        except subprocess.TimeoutExpired:
            r = 124
        open(p[3], 'w', encoding='utf-8', newline='').write(t)
        print('CAUGHT' if r else 'missed', p[0], flush=True)
        miss += not r
print(miss, 'missed')
