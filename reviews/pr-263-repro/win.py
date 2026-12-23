import sys,glob,os
MAXT=1<<15
def old(s,a):
    z=a;l=0
    while l<80 and z<len(s): l+= s[z]==10; z+=1
    return z
def new(s,a):
    z=old(s,a)
    while z-a>MAXT-2:
        z-=1
        while z>a and s[z-1]!=10: z-=1
    return z
worst=[];bad=0;cut=0;n=0
for pat in sys.argv[1:]:
  for f in sorted(glob.glob(pat)):
    s=open(f,'rb').read()
    if not s: continue
    starts=[0]+[i+1 for i,c in enumerate(s) if c==10 and i+1<len(s)]
    mo=mn=0
    for a in starts:
        o=old(s,a);z=new(s,a);n+=1
        mo=max(mo,o-a);mn=max(mn,z-a)
        if z!=o: cut+=1
        if z-a>MAXT-2 or z==a or (z<len(s) and s[z-1]!=10): bad+=1; print("BAD",f,a,z)
        if z!=o and s[o-1]==10 and s[z-1]!=10: print("midline",f,a)
    worst.append((mo,mn,f))
worst.sort()
for w in worst[-4:]: print(w)
print("starts",n,"cut",cut,"bad",bad)
