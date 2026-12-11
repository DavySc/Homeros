import sys, glob, collections
bad = n = 0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i, line in enumerate(open(f, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line or line.startswith('#'): continue
        p = line.split('~', 5)
        n += 1
        if len(p) != 6: print('MALFORMED', f, i); bad += 1; continue
        try: s = open(p[3], encoding='utf-8').read()
        except OSError as e: print('NOFILE', f, i, e); bad += 1; continue
        c = s.count(p[4].replace('¶', '\n'))
        if c != 1: print('APPLIES %d times' % c, f, i, p[0]); bad += 1
print(n, 'plants,', bad, 'bad')
