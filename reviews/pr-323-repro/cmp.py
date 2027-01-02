import sys, os, random, subprocess, importlib.util, tempfile, collections
P='/home/claude/pr323'
spec=importlib.util.spec_from_file_location('oc', P+'/tools/org_conform.py'); oc=importlib.util.module_from_spec(spec); src=open(P+'/tools/org_conform.py').read(); src=src[:src.rindex('main()')]; oc.__dict__['__file__']=P+'/tools/org_conform.py'; exec(compile(src,'oc','exec'),oc.__dict__)
TEX=oc.TEX+['$y$','\\(z\\)','$$w$$','\\[v\\]','$1','$']
def mine(r):
    out=[]
    for _ in range(r.randint(1,6)):
        body=' '.join(r.choice(TEX+['a','b ','x']) for _ in range(r.randint(0,4)))
        out.append(r.choice(['','','#+caption: ','#+CAPTION[$s$]: ','#+name: ','#+attr_latex: ','\\begin{equation}\n','\\begin{equation}','  \\begin{align*}\n','\\end{equation}\n','\\end{equation}','- ','| ','* ','#+begin_quote\n','#+end_quote\n','[fn:1] ','#+LATEX_HEADER: ','#+LaTeX_Header: ','#+latex_header:x','#+LATEX_HEADER_EXTRA: ','#+LATEX_HEADER:: ',': ','# ','\n'])+body+r.choice(['','','\n\\end{equation}','\n  \\end{align*}',' ','\t']))
    return '\n'.join(out)+r.choice(['\n',''])
def mine2(r):
    out=[]
    T=TEX+['é$x$','$é$ ','²\\(a\\)','$x$\r','\\[\n','\\]','$$','$$\n','\\begin{x}','\\end{x}','*$a$','/$a$/','_{$a$}','^{\\(b\\)}','[[x][$l$]]','[fn::$f$]','<<$t$>>','@@l:$e$@@','{{{m($x$)}}}','src_c{$}','~$~','$x$-','$x$a','($x$)','"$x$"',"'$x$'",'$\\alpha$','\\alpha$x$','$a$,','\\$x$','$x\\$','$-$','$.$','$a b$','$a\n\nb$','$a\nb\nc\nd$']
    for _ in range(r.randint(1,7)):
        body=r.choice(['',' ','']).join(r.choice(T+['a','b ','x','|']) for _ in range(r.randint(0,5)))
        out.append(r.choice(['','','','- ','  - ','1. ','- [ ] ','- t :: ','| ','|-\n| ','* ','** TODO ','* COMMENT ','  ','\t','#+caption: ','#+begin_quote\n','#+end_quote\n','#+begin_src c\n','#+end_src\n','#+begin_example\n','#+end_example\n','#+begin_verse\n','#+end_verse\n',':DRAWER:\n',':END:\n','[fn:1] ','# ',': ','\\begin{eq}\n','  \\begin{eq}\n','\t\\begin{eq*}','- \\begin{eq}\n','\\end{eq}\n','  \\end{eq}','\n','#+TBLFM: ','CLOCK: ','SCHEDULED: ','#+LATEX_HEADER: ','#+latex_header: é ','#+LATEX_HEADER:\t','#+LATEX_HEADER','#+LATEX_HEADER:x:y: ',' #+LATEX_HEADER: ','#+LATEX_HEADER: \\x\r'])+body+r.choice(['','','',' ','\r','\n\\end{eq}','\n  \\end{eq}']))
    return '\n'.join(out)+r.choice(['\n','','\n\n'])
def split(out,names):
    d,cur={},None
    for l in out.decode('utf-8','replace').split('\n'):
        if l.startswith('== ') and os.path.basename(l[3:]) in names: cur=os.path.basename(l[3:]); d[cur]=[]
        elif cur and l.startswith('!'): d[cur].append(l)
    return d
mode,n,seed=sys.argv[1],int(sys.argv[2]),int(sys.argv[3])
r=random.Random(seed); tmp=tempfile.mkdtemp(dir='/tmp'); files=[]
for i in range(n):
    p='%s/t%05d.org'%(tmp,i); open(p,'w',encoding='utf-8',newline='').write((mine if mode=='m' else mine2 if mode=='x' else oc.gen_show)(r)); files.append(p)
env=dict(os.environ,TZ='UTC'); cnt=collections.Counter(); shown=0
for k in range(0,n,400):
    part=files[k:k+400]; names={os.path.basename(f) for f in part}
    real=split(subprocess.run(['emacs','-Q','--batch','-l','/home/claude/rv/real.el']+part,capture_output=True,env=env).stdout,names)
    show=split(subprocess.run(['emacs','-Q','--batch','-l',P+'/tools/org_show.el']+part,capture_output=True,env=env).stdout,names)
    drv=split(subprocess.run([P+'/build/san/org_drv','-s']+part,capture_output=True).stdout,names)
    for f in part:
        b=os.path.basename(f); R=real.get(b,[]); S=show.get(b,[]); D=drv.get(b,[])
        if any(l.startswith('!error') for l in R+S): cnt['error']+=1; continue
        made=[l.split()[1:3] for l in R if l.startswith('!made')]; ov=[l.split()[1:3] for l in R if l.startswith('!ov')]
        st=[l.split()[1:3] for l in S if l.startswith('!tex')]; dt=[l.split()[1:3] for l in D if l.startswith('!tex')]
        cnt['texts']+=1; cnt['with tex']+=bool(ov)
        ks=[]
        if [l for l in S if l[:2]=='!h']!=[l for l in D if l[:2]=='!h']: ks.append('hdr')
        if S!=D: ks.append('drv!=show.el')
        if sorted(set(map(tuple,made)))!=sorted(map(tuple,st)): ks.append('show.el!=made')
        if ov!=st: ks.append('show.el!=overlays')
        if ov!=dt: ks.append('drv!=overlays')
        for x in ks:
            cnt[x]+=1
        if ks and shown<int(sys.argv[4]) and (len(sys.argv)<6 or sys.argv[5] in ks):
            shown+=1; print(ks, repr(open(f,encoding='utf-8',newline='').read())); print(' ov',ov,'\n made',made,'\n show',st,'\n drv',dt)
print(mode,seed,dict(cnt))
