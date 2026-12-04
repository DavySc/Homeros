import glob,sys,collections
bad=0;n=0;seen=collections.Counter()
for p in sorted(glob.glob('tests/plants/*.txt')):
    for i,l in enumerate(open(p,encoding='utf-8'),1):
        l=l.rstrip('\n')
        if not l or l.startswith('#'): continue
        f=l.split('~',5)
        if len(f)<6: print('SHORT',p,i); bad+=1; continue
        n+=1
        try: src=open(f[3],encoding='utf-8',errors='surrogateescape').read()
        except OSError: print('NOFILE',p,i,f[3]); bad+=1; continue
        c=src.count(f[4].replace('¶','\n'))
        if c!=1: print('COUNT',c,p,i,f[0]); bad+=1
        seen[l]+=1
for l,c in seen.items():
    if c>1: print('DUP',c,l[:80])
print(n,'plants',bad,'bad')
