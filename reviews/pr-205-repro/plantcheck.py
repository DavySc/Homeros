import sys,glob
bad=0;n=0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for ln,line in enumerate(open(f,encoding='utf-8'),1):
        line=line.rstrip('\n')
        if not line or line.startswith('#'): continue
        p=line.split('~',5)
        if len(p)<6: continue
        path,old=p[3],p[4].replace('¶','\n')
        try: s=open(path,encoding='utf-8',errors='surrogateescape').read()
        except OSError: print('NOFILE',f,ln,path); bad+=1; continue
        n+=1
        c=s.count(old)
        if c!=1: print('COUNT',c,f,ln,path,repr(old[:70])); bad+=1
print(n,'plants',bad,'bad')
