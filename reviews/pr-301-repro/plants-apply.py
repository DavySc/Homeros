"""every plant in tests/plants/*.txt applies exactly once (run in a checkout)"""
import glob, sys
bad = n = 0
for p in sorted(glob.glob('tests/plants/*.txt')):
    for i, l in enumerate(open(p), 1):
        l = l.rstrip('\n')
        if not l or l[0] == '#': continue
        f = l.split('~', 5)
        if len(f) < 6: print(f'{p}:{i}: short'); bad += 1; continue
        n += 1
        if f[2]: continue   # a command runs first: the text may not be there yet
        try: c = open(f[3]).read().count(f[4].replace('¶', '\n'))
        except OSError: c = -1
        if c != 1: print(f'{p}:{i}: applies {c} times: {f[0]}'); bad += 1
print(f'{n} plants, {bad} that do not apply once')
sys.exit(bad != 0)
