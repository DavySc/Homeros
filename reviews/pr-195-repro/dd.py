import subprocess,sys,os
seed,pat=sys.argv[1],sys.argv[2]
os.path.exists('/tmp/p4.last') and os.remove('/tmp/p4.last')
subprocess.run(['./p4',seed,'1500'],capture_output=True)
keys=open('/tmp/p4.last').read().splitlines()
def bad(ks):
    open('/tmp/dd.keys','w').write('\n'.join(ks)+'\n')
    r=subprocess.run(['./p5','/tmp/dd.keys'],capture_output=True,text=True,errors='replace')
    return pat in r.stderr
assert bad(keys)
n=2
while len(keys)>=2:
    ch=max(1,len(keys)//n); cut=False
    for i in range(0,len(keys),ch):
        t=keys[:i]+keys[i+ch:]
        if bad(t): keys=t; n=max(n-1,2); cut=True; break
    if not cut:
        if ch==1: break
        n=min(n*2,len(keys))
bad(keys); open(f'/tmp/min.{seed}.keys','w').write('\n'.join(keys)+'\n'); print(seed,keys)
