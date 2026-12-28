import glob,sys
bad=0;n=0
for f in sorted(glob.glob('tests/plants/*.txt')):
    for i,l in enumerate(open(f),1):
        l=l.rstrip('\n')
        if not l or l[0]=='#': continue
        p=l.split('~',5)
        if len(p)<6: print('SHORT',f,i); bad+=1; continue
        n+=1
        try: s=open(p[3]).read()
        except Exception as e: print('NOFILE',f,i,p[3]); bad+=1; continue
        c=s.count(p[4].replace('¶','\n'))
        if c!=1: print('COUNT',c,f,i,p[0][:70]); bad+=1
print(n,'plants',bad,'bad')
