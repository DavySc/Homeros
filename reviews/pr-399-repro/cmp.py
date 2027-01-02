import re,sys
def rd(f):
    d={}; cur=None
    for l in open(f,errors='replace'):
        m=re.match(r'\s*(\d+) (.*?)\t\| (.*)',l)
        if m: cur=int(m.group(1)); d[cur]=[m.group(2),m.group(3).strip()]
        elif cur is not None: d[cur][1]+=' / '+l.strip()
    return d
a=rd(sys.argv[1]); b=rd(sys.argv[2])
acc=ref=by=wr=okrun=0
for i in sorted(a):
    t=b[i][1]; ok='successfully' in t; both='first=1 second=1' in t
    if a[i][1].startswith('REFUSED'):
        ref+=1
        if ok and both: wr+=1; print('WRONGLY REFUSED',i,a[i][0],t[:100])
    else:
        acc+=1
        if a[i][1]!=t and not ('Completion' in t): pass
        if (ok and not both) or 'Msg 105,' in t or 'Msg 113,' in t: by+=1; print('BYPASS',i,a[i][0],t[:120])
        if ok and both: okrun+=1
print('accepted',acc,'(ran whole:',okrun,') refused',ref,'bypass',by,'wrongly refused',wr)
