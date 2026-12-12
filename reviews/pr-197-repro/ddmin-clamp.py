import subprocess,os,sys
seed=sys.argv[1]
def run(x,ks=None,n=600):
    env=dict(os.environ,MNOCLIP='1',MSEED0=seed,MSEED1=seed,MKEYS=str(len(ks) if ks else n),MTRACE='1')
    if ks is not None: env['MREPLAY']='1'
    r=subprocess.run(['./fx-'+x],input=(' '.join(ks)+'\n') if ks else '',capture_output=True,text=True,env=env)
    return r.stdout.split('\n')
full=run('N')
keys=[l.split()[1] for l in full if l.startswith('K ')]
def st(x,ks): return [l for l in run(x,ks) if l.startswith('k ')]
def bad(ks):
    a,b=st('N',ks),st('K',ks)
    return len(a)==len(ks) and a!=b
lo=1
while not bad(keys[:lo]): lo+=1
ks=keys[:lo]; print(lo,'keys')
i=0
while i<len(ks):
    t=ks[:i]+ks[i+1:]
    if bad(t): ks=t
    else: i+=1
print(' '.join(ks))
names=[]
sp={27:'<Esc>',13:'<CR>',127:'<BS>',9:'<Tab>'}
for k in ks:
    k=int(k)
    if k>=0x200000:
        v=k-0x200000; w=v%32; r=v//32//4096; c=v//32%4096
        names.append('<%s:%d,%d>'%({0:'LeftMouse',16:'LeftDrag',17:'LeftRelease'}.get(w,'W%d'%w),r,c))
    elif k in sp: names.append(sp[k])
    elif k<32: names.append('<C-%s>'%chr(k+96))
    elif k<0x110000: names.append(chr(k))
    else: names.append('KEY%d'%k)
print(names)
for x in 'NK': print(x, st(x,ks)[-2:])
