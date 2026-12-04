import subprocess, os, re, sys
X='/home/claude/p203'
env=dict(os.environ, PATH='/home/claude/Homeros/tools-env/bin:'+os.environ['PATH'])
def sh(c,t=2400): return subprocess.run(c, shell=True, cwd=X, capture_output=True, timeout=t, env=env, stdin=subprocess.DEVNULL)
def lines(f, pred=lambda l: True):
    return [l for l in open(X+'/tests/plants/'+f,encoding='utf-8').read().split('\n') if l and l[0]!='#' and pred(l)]
L=lines('org-agenda.txt')
L+=lines('org.txt', lambda l: 'O_TS' in l.split('~',5)[4] or 'O_TS' in l.split('~',5)[5])
L+=lines('keys.txt', lambda l: 'cit stamps CLOSED in UTC' in l or 'copies three of its four' in l or '4-key map' in l or 'SPC o a m' in l)
L+=[l for l in sys.argv[1:]]
CC=re.compile(r'(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned', re.M)
for i,l in enumerate(L):
    name,target,prep,f,old,new=l.split('~',5)
    old,new=old.replace('¶','\n'),new.replace('¶','\n')
    s=open(X+'/'+f).read()
    if s.count(old)!=1: print(i+1,'BROKEN',name,flush=True); continue
    open(X+'/'+f,'w').write(s.replace(old,new))
    try:
        r=sh((prep+' && ' if prep else '')+'make -s '+target)
        o=(r.stdout+r.stderr).decode(errors='replace')
        st='NOT CAUGHT' if r.returncode==0 else 'NOBUILD' if CC.search(o) else 'caught'
        print(i+1, st, name, '|', target, '|', o[-160:].replace('\n',' / '), flush=True)
    finally: open(X+'/'+f,'w').write(s)
sh('make -s -j2 san-objs')
print('DONE',flush=True)
