import sys,subprocess
rev=sys.argv[1]
def show(p):
    return subprocess.run(['git','show',rev+':'+p],capture_output=True).stdout.decode('utf-8','replace')
cache={}
bad=tot=0
for ln,line in enumerate(show('tests/plants/org.txt').split('\n'),1):
    if not line.strip() or line.startswith('#'): continue
    p=line.split('~',5); tot+=1
    if p[3] not in cache: cache[p[3]]=show(p[3])
    c=cache[p[3]].count(p[4].replace('¶','\n'))
    if c!=1: bad+=1; print(' ',ln,c,p[0][:70])
print(rev,tot,'plants',bad,'bad')
