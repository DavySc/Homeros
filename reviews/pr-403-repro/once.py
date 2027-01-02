# every plant applies exactly once on the tree in argv[1]
import sys, glob, os
root = sys.argv[1]
bad = n = 0
for pf in sorted(glob.glob(os.path.join(root, 'tests/plants/*.txt'))):
    for i, l in enumerate(open(pf, encoding='utf-8', errors='surrogateescape').read().split('\n'), 1):
        if not l or l.startswith('#'): continue
        p = l.split('~', 5)
        if len(p) < 6: print('SHORT', pf, i); bad += 1; continue
        n += 1
        try: s = open(os.path.join(root, p[3]), encoding='utf-8', errors='surrogateescape').read()
        except OSError: print('NOFILE', pf, i, p[3]); bad += 1; continue
        c = s.count(p[4].replace('¶', '\n'))
        if c != 1: print('COUNT', c, os.path.basename(pf), i, p[0][:80]); bad += 1
print(n, 'plants,', bad, 'bad')
