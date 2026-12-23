# every plant line must apply exactly once: python3 reviews/pr-296-repro/plants-count.py (in the repo's root)
import glob
bad = tot = 0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i, l in enumerate(open(f, encoding='utf-8'), 1):
        l = l.rstrip('\n')
        if not l or l.startswith('#'): continue
        p = l.split('~', 5)
        tot += 1
        c = open(p[3], encoding='utf-8', errors='surrogateescape').read().count(p[4].replace('¶', '\n'))
        if c != 1: bad += 1; print(f, i, c, p[0][:90])
print(tot, 'lines,', bad, 'that do not apply once')
