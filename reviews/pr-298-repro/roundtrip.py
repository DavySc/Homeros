# Review of PR 298: odd files opened by the core and written back with :w
# must keep their bytes.  python3 roundtrip.py DRV N SEED  (DRV: the headless
# driver /mnt/project-files/core-perf/drv.c built on the tree)
import random,subprocess,sys,os,shutil
drv,N,seed=sys.argv[1],int(sys.argv[2]),int(sys.argv[3])
r=random.Random(seed);B=1<<16
bits=[b"\n",b"\r\n",b"\r",b"\r\r\n",b"\n\r",b"x",b"\0",b"\xff",b"\xc3",b"\xe2\x82\xac",b"\xf0\x9f\x98\x80",b"\xed\xa0\x80",b"\xe2\x82",b"abc def ghi jkl mno"]
bad=0;kinds={}
for i in range(N):
    kind=r.choice(["any","dos","unix","dos+lf","crs","utf8dos"])
    n=r.randrange(4)*B+r.choice([r.randrange(40),B-20+r.randrange(40)])
    w={"any":[1]*14,"dos":[0,8,0,0,0,1,0,0,0,1,1,0,0,30],"unix":[8,0,1,0,0,1,1,1,0,1,1,0,0,30],"dos+lf":[0,8,0,0,0,0,0,0,0,0,0,0,0,30],"crs":[0,3,9,2,0,1,0,0,0,0,0,0,0,0],"utf8dos":[0,3,0,0,0,0,0,0,0,9,9,0,0,0]}[kind]
    d=bytearray()
    while len(d)<n: d+=r.choices(bits,w)[0]
    d=d[:n]
    if kind!="unix" and r.random()<.7:
        for e in range(B,len(d),B):
            if r.random()<.6: d[e-1:e+1]=b"\r\n"
    if kind=="dos+lf" and len(d)>2:
        q=len(d)-1 if r.random()<.6 else r.randrange(1,len(d)); d[q]=10; d[q-1]=121
    if r.random()<.3 and d: d+=r.choice([b"\n",b"\r\n",b"\r",b"z"])
    open("f.txt","wb").write(d)
    shutil.rmtree("st",1);os.mkdir("st")
    o=subprocess.run([drv,"f.txt","w::w\\r"],capture_output=True,text=True,env={**os.environ,"XDG_STATE_HOME":os.path.abspath("st")})
    back=open("f.txt","rb").read()
    msg=[l for l in o.stdout.splitlines() if l.startswith("w ")]
    if back!=bytes(d) or not msg or "written" not in msg[0]:
        bad+=1;open("bad-%d-%d.txt"%(seed,i),"wb").write(d);print("DIFF",seed,i,kind,len(d),len(back),msg[:1],o.returncode)
    kinds[kind]=kinds.get(kind,0)+1
print(N,"files",kinds,bad,"differ")
