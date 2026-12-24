import sys,glob,collections
bad=0;n=0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i,l in enumerate(open(f).read().split('\n'),1):
        if not l or l.startswith('#'): continue
        p=l.split('~',5)
        if len(p)<6: print('SHORT',f,i); bad+=1; continue
        old=p[4].replace('¶','\n'); n+=1
        try: c=open(p[3]).read().count(old)
        except Exception as e: c=-1
        if c!=1: print('BROKEN',f,i,c,p[0]); bad+=1
print(n,'plants',bad,'broken')
