import sys,glob
bad=0;n=0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i,l in enumerate(open(f,encoding='utf-8'),1):
        l=l.rstrip('\n')
        if not l or l.startswith('#'): continue
        p=l.split('~',5)
        if len(p)<6: print('short',f,i); bad+=1; continue
        n+=1
        try: s=open(p[3],encoding='utf-8',errors='surrogateescape').read()
        except Exception as e: print('nofile',f,i,p[3]); bad+=1; continue
        c=s.count(p[4].replace('¶','\n'))
        if c!=1: print('count',c,f,i,p[0]); bad+=1
print(n,'plants',bad,'bad')
