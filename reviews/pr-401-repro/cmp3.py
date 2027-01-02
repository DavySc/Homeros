import re,sys
def rd(f):
    d={}; cur=None
    for l in open(f,errors='replace'):
        m=re.match(r'\s*(\d+) (.*?)\t\| (.*)',l)
        if m: cur=int(m.group(1)); d[cur]=[m.group(2),m.group(3).strip()]
        elif cur is not None: d[cur][1]+=' / '+l.strip()
    return d
n,o,u=rd('pr.txt'),rd('old.txt'),rd('off.txt')
print(len(n),len(o),len(u))
diff=0;bad=0;byp=0;wr=0;ref=0
for i in sorted(n):
    rn=n[i][1].startswith('REFUSED'); ro=o[i][1].startswith('REFUSED'); t=u[i][1]
    ok='successfully' in t; both='first=1 second=1' in t
    ref+=rn
    if rn and ok and both: wr+=1; print('WRONGLY REFUSED',i,repr(n[i][0]))
    if not rn and ((ok and not both) or 'Msg 105,' in t or 'Msg 113,' in t): byp+=1; print('BYPASS',i,repr(n[i][0]),t[:100])
    if rn!=ro:
        diff+=1
        if not rn or ok: bad+=1; print('DIFF BAD',i,repr(n[i][0]),t[:100])
        elif diff<=6: print('diff',i,repr(n[i][0]),'| unchecked:',t[:110])
print('values',len(n),'refused now',ref,'differ from base',diff,'of those bad',bad,'bypass',byp,'wrongly refused',wr)
