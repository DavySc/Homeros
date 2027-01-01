# meas.py SEED NNAMES NMEMBERS OUT: at random places in LevelDB where a name of 4+ letters is written, cut the line there,
# type its first letter (members: the . or -> alone, then one letter) in the real editor with real clangd,
# and record where the wanted name stands in the popup. Both binaries, alternating per file.
import sys,re,random,glob,json,os,time
from ed import Ed
seed,NN,NM,OUT=int(sys.argv[1]),int(sys.argv[2]),int(sys.argv[3]),sys.argv[4]
L='/tmp/leveldb'; random.seed(seed)
KW=set('return static const class struct public private void unsigned while else sizeof namespace template using break continue switch case default'.split())
S=[]
for f in sorted(glob.glob(L+'/db/*.cc')+glob.glob(L+'/table/*.cc')+glob.glob(L+'/util/*.cc')):
    if 'test' in f or 'bench' in f: continue
    for ln,l in enumerate(open(f).read().split('\n'),1):
        if not l.isascii() or '\t' in l: continue
        for m in re.finditer(r'(?<![\w"#])([A-Za-z_]\w{3,})',l):
            pre=l[:m.start()]
            if not pre.startswith('  ') or '//' in pre or pre.count('"')%2 or m[1] in KW: continue
            mm=re.search(r'(\.|->)$',pre)
            S.append((f,ln,m.start(),m[1],mm[1] if mm else ''))
random.shuffle(S)
P=[s for s in S if s[4]][:NM]+[s for s in S if not s[4]][:NN]
byf={}
for s in P: byf.setdefault(s[0],[]).append(s)
K=re.compile(r' (Function|Variable|Method|Class|Field|Struct|Text|Enum|Constructor|Snippet|EnumMember|Constant|TypeParameter|Keyword|Module|Interface|Property|File|Unit|Value|Reference|Folder|Color|Event|Operator)\b')
BIN={'main':'/home/claude/rv/homeros-main','pr':'/home/claude/rv/homeros-pr'}
def rows(e,x0):
    y=e.scr.cursor.y; out=[]
    for l in e.scr.display[y+1:]:
        if not K.search(l[x0:]) : break
        out.append(l[x0:].split()[0])
    return out
def settle(e,x0,mx=8):
    end=time.time()+mx; r=[]
    while time.time()<end:
        e.pump(.25); r=rows(e,x0)
        if r: break
    prev=None
    while time.time()<end+2:
        e.pump(.8); r2=rows(e,x0)
        if r2==prev: break
        prev=r2
    return prev or r
res=[]; n=0
for fi,(f,ss) in enumerate(sorted(byf.items())):
    order=['main','pr'] if fi%2==0 else ['pr','main']
    for b in order:
        e=Ed(BIN[b],f,L,b+str(seed)); e.pump(10,quiet=4)
        for (_,ln,col,w,mem) in ss:
            c0=col-len(mem)
            e.keys(':%d\r'%ln,.2); e.keys('zt',.1); e.keys('0',.1)
            if c0: e.keys('%dl'%c0,.1)
            e.keys('C',.2)
            if mem:
                for ch in mem: e.keys(ch,.05)
                x0=e.scr.cursor.x  # after the trigger the word starts here
                r0=settle(e,e.scr.cursor.x)
                res.append(dict(bin=b,file=os.path.basename(f),line=ln,want=w,kind='member',k=0,got=r0[:12]))
            xw=e.scr.cursor.x
            e.keys(w[0],.05); r1=settle(e,xw)
            res.append(dict(bin=b,file=os.path.basename(f),line=ln,want=w,kind='member' if mem else 'name',k=1,got=r1[:12]))
            e.keys('\x1b',.2); e.keys('u',.3)
            n+=1; json.dump(res,open(OUT,'w'))
            print(b,os.path.basename(f),ln,w,mem or '-',res[-1]['got'][:4],flush=True)
        e.close()
