# replay.py SNIP.PY RECORDED: every recorded case against a live Neovim with snip.py's own SETUP
import sys,os
src=open(sys.argv[1]).read().rsplit('\nmain()',1)[0]
sys.argv=[sys.argv[0]]+sys.argv[2:]
exec(src)
def unesc(s):
    o='';i=0
    while i<len(s):
        if s[i]=='\\': i+=1; o+={'n':'\n','t':'\t'}.get(s[i],s[i])
        else: o+=s[i]
        i+=1
    return o
L=open(sys.argv[1],encoding='utf-8',errors='surrogateescape').read().split('\n')
if L[-1]=='': L.pop()
cs=[L[i:i+4] for i in range(0,len(L),4)]
cases=[{'body':unesc(b),'pre':unesc(p),'keys':[' ' if t=='<Space>' else t for t in k.split(' ') if t]} for b,p,k,w in cs]
with ThreadPoolExecutor(os.cpu_count()) as x: nv=[w for part in x.map(nvim1,[[c] for c in cases]) for w in part]
bad=0
for i,(b,p,k,w) in enumerate(cs):
    if nv[i] in ('refused','hang'): got=nv[i]
    else:
        q=nv[i].split(' ',3); got='%s %s %s %s'%(q[0],q[1],q[2],esc(q[3]))
    if got!=w:
        bad+=1
        if bad<=15: print('case',i,repr(b),repr(p),k,'\n  rec ',w,'\n  nvim',got)
print('replay: %d of %d recorded cases differ from live Neovim'%(bad,len(cs)))
