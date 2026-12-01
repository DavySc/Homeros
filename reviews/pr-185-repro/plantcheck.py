import sys,glob,os
T=sys.argv[1]; bad=0; n=0
for f in sorted(glob.glob(T+'/tests/plants/*.txt')):
    for l in open(f).read().split('\n'):
        if not l or l.startswith('#'): continue
        p=l.split('~',5); n+=1
        try: s=open(os.path.join(T,p[3])).read()
        except Exception as e: print('NOFILE',l[:80]); bad+=1; continue
        if s.count(p[4].replace('¶','\n'))!=1: print('BAD',s.count(p[4].replace('¶','\n')),l[:100]); bad+=1
print(n,'plants',bad,'bad')
