import sys
def case(path,n):
    k=0;out=[]
    for ln in open(path):
        if ln[0]=='C': k+=1
        if k==n: out.append(ln.rstrip())
    return out
p,n=sys.argv[1],int(sys.argv[2])
c=case(p,n)
cl=int(c[0].split()[4])
for ln in c:
    if ln[0] in 'CVWS': print(ln)
    elif ln[0]=='R': print('R',repr(bytes.fromhex(ln[2:]).decode()))
    elif ln[0]=='F':
        t=bytes.fromhex(ln[2:]).decode().split('\n')
        print('lines',len(t))
        for i in range(max(0,cl-8),min(len(t),cl+2)): print(i,repr(t[i]))
if len(sys.argv)>3:
    open(sys.argv[3],'w').write('\n'.join(c)+'\n')
