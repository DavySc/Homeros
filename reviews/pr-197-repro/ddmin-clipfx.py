import subprocess,sys,os
keys=[l.split()[1] for l in open('trA.log') if l.startswith('K ')]
# cut to first diverging key
def out(x,ks):
    env=dict(os.environ,MREPLAY='1',MSEED0='1',MSEED1='1',MKEYS=str(len(ks)))
    r=subprocess.run(['./clipfx-'+x],input=' '.join(ks)+'\n',capture_output=True,text=True,env=env)
    return [l for l in r.stdout.split('\n') if l.startswith('k ')]
def bad(ks):
    a,b=out('A',ks),out('B',ks)
    return len(a)==len(ks) and a!=b
n=1
while not bad(keys[:n]): n+=1
ks=keys[:n]; print(n,'keys')
i=0
while i<len(ks):
    t=ks[:i]+ks[i+1:]
    if bad(t): ks=t
    else: i+=1
print(' '.join(ks))
for k in ks:
    k=int(k)
    if k>=0x200000:
        v=k-0x200000; print('mouse what',v%32,'row',v//32//4096,'col',v//32%4096)
    else: print(k, chr(k) if 32<=k<127 else '')
for x in 'AB': print(x, out(x,ks)[-2:])
