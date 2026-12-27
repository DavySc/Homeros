import subprocess, sys, collections
for f in ['diag','float','fold','markdown','screens']:
    p = f'tests/test_core_{f}.txt'
    old = subprocess.run(['git','show','446941f7:'+p],capture_output=True).stdout.decode('utf-8','surrogateescape').split('\n')
    new = open(p,encoding='utf-8',errors='surrogateescape').read().split('\n')
    assert len(old)==len(new), (f,len(old),len(new))
    changed=bad=0; kinds=collections.Counter(); pos=collections.Counter(); ex=[]
    for a,b in zip(old,new):
        if a==b: continue
        changed+=1; kinds[a[:1]]+=1
        if a[:2]=='R ':   # hex row
            ha,hb=a[2:],b[2:]
            ok = len(ha)==len(hb) and all(ha[i:i+2]==hb[i:i+2] or (ha[i:i+2]=='7e' and hb[i:i+2]=='20') for i in range(0,len(ha),2))
        else:
            ok = len(a)==len(b) and all(x==y or (x=='~' and y==' ') for x,y in zip(a,b))
        if not ok:
            bad+=1
            if len(ex)<3: ex.append((a[:90],b[:90]))
    lk=collections.Counter()
    for l in new:
        if l[:1] in 'SR' and (('~' in l) if l[:1]=='S' else any(l[i:i+2]=='7e' for i in range(2,len(l),2))): lk[l[:1]]+=1
    print(f,'lines',len(new),'changed',changed,'bad',bad,dict(kinds),'screen rows still holding ~:',dict(lk))
    for e in ex: print('  BAD',e)
