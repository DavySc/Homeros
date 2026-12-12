import sys,glob
bad=0;n=0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i,l in enumerate(open(f,encoding='utf-8').read().split('\n'),1):
        if not l or l.startswith('#'): continue
        p=l.split('~',5); n+=1
        if len(p)<6: print('SHORT',f,i); bad+=1; continue
        try: s=open(p[3]).read()
        except Exception as e: print('NOFILE',f,i,p[3]); bad+=1; continue
        c=s.count(p[4].replace('¶','\n'))
        if c!=1: print('APPLIES',c,f,i,p[0]); bad+=1
print(n,'plants',bad,'bad')
