# applies.py REV: the plants of tests/plants/sql.txt at REV that do not apply exactly once
import subprocess, sys
rev = sys.argv[1]
show = lambda p: subprocess.run(['git', 'show', f'{rev}:{p}'], capture_output=True, text=True).stdout
for l in show('tests/plants/sql.txt').splitlines():
    if not l or l.startswith('#'): continue
    p = l.split('~', 5)
    c = show(p[3]).count(p[4].replace('¶', '\n'))
    if c != 1: print(rev[:8], c, 'times:', p[0], '|', p[4][:70])
