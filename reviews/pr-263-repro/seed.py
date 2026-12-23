import sys
M=(1<<64)-1
s=open(sys.argv[1],'rb').read()
MAXT=1<<15
def old(a):
    z=a;l=0
    while l<80 and z<len(s): l+= s[z]==10; z+=1
    return z
hits=[]
for SEED in range(0,int(sys.argv[2])):
    seed= 88172645463325252 if SEED==0 else (2*SEED+1)&M
    for c in range(440):
        if c%11!=2 or c in (2,24): continue
        r=((seed^(c+1))*0x9E3779B97F4A7C15 | 1)&M
        def rnd(n):
            global r
            r^=(r<<13)&M; r^=r>>7; r^=(r<<17)&M; return r%n
        if rnd(7)!=1: continue
        a=rnd(len(s))
        while a and s[a-1]!=10: a-=1
        if old(a)-a>MAXT-2: hits.append((SEED,c,old(a)-a))
print(hits[:10], len(hits))
