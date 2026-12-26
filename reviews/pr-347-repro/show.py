import sys; sys.path.insert(0,'.')
from cmp import parse
o=parse(sys.argv[1]); n=parse(sys.argv[2]); i=int(sys.argv[3])
for j in map(int,sys.argv[4:]):
    a=o[i]['scr'][j] if j<len(o[i]['scr']) else []; b=n[i]['scr'][j] if j<len(n[i]['scr']) else []
    print('--- case',i,'after token',j,o[i]['T'][j-1] if j else '', 'marks',o[i]['M'][j] if j<len(o[i]['M']) else None,n[i]['M'][j] if j<len(n[i]['M']) else None)
    for r in range(max(len(a),len(b))):
        x=a[r] if r<len(a) else '<none>'; y=b[r] if r<len(b) else '<none>'
        print(('  ' if x==y else '! ')+'%-45s | %s'%(x[:45],y[:45]))
