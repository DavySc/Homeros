import sys,glob
bad=0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for ln,line in enumerate(open(f,encoding='utf-8'),1):
        line=line.rstrip('\n')
        if not line or line.startswith('#'): continue
        p=line.split('~',5)
        if len(p)<6: print('short',f,ln); continue
        try: src=open(p[3],encoding='utf-8').read()
        except Exception as e: print('nofile',f,ln,p[3]); bad+=1; continue
        c=src.count(p[4].replace('¶','\n'))
        if c!=1: print(c,f,ln,p[0]); bad+=1
print('bad',bad)
