import sys,re
for f in sys.argv[1:]:
    L=open(f).read().split('\n'); i=0
    while i<len(L):
        l=L[i]
        if re.match(r'^[Nd]{3} ',l) and 'd' in l[:3]:
            n,h,p,b=[x.split(' ',5+0)[-1] if 0 else x.strip().split(' ',1)[1] for x in L[i+1:i+5]]
            tag=('head=base' if h==b else 'head=prev' if h==p else 'NEW')
            if l[0]=='d': print(f[3:5],tag,l[:170]); 
            if l[0]=='d' and tag!='head=base':
                for x in L[i+1:i+5]: print('      ',x.strip()[:170])
            i+=5
        else: i+=1
