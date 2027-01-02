"""same.py KIND SETUP.sql then pairs on stdin as lines 'before ||| now': what SPC m s's code (test_sql same KIND -o) says of each.
Output per pair: own r ran some (own: 1 differ on the data there, 0 not, -1 failed; r: 1 differ on a made-up database, 0 none), then what it shows."""
import subprocess, sys, os
kind, setup = sys.argv[1], open(sys.argv[2]).read()
pairs = [l.rstrip('\n').split(' ||| ') for l in sys.stdin if ' ||| ' in l]
text = '\0'.join([setup] + [x for p in pairs for x in p]) + '\0'
r = subprocess.run(['/home/claude/r382/build/san/test_sql', 'same', kind, '-o'], input=text.encode(), capture_output=True, timeout=900)
if r.stderr: print('STDERR', r.stderr.decode('latin1')[:3000])
out = r.stdout.decode('latin1').split('\0')[:-1]
for (a, b), o in zip(pairs, out):
    head, _, show = o.partition('\n')
    print('==', a, '|||', b); print('   own/made/ran/some:', head)
    if '-v' in sys.argv: print(show.replace('\xff', 'ROW ').replace('\xfe', 'HEAD ').replace('\xfd','ERR ')[:1500])
print('rc', r.returncode, len(out), 'of', len(pairs))
