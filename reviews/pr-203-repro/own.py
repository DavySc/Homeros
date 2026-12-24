import subprocess, os
X='/home/claude/x203'
def sh(c): return subprocess.run(c, shell=True, cwd=X, capture_output=True, timeout=900)
for i,l in enumerate(open(X+'/tests/plants/org-agenda.txt',encoding='utf-8').read().split('\n')):
    if not l or l[0]=='#': continue
    name,target,prep,f,old,new=l.split('~',5)
    old,new=old.replace('¶','\n'),new.replace('¶','\n')
    s=open(X+'/'+f).read()
    assert s.count(old)==1
    open(X+'/'+f,'w').write(s.replace(old,new))
    try:
        b=sh('make -s -j2 san-objs 2>&1 | grep -c " error"').stdout.strip()
        r=sh('bash /tmp/t-oa.sh' if 'org_agenda' in target else 'bash /tmp/t-ov.sh')
        print(i+1, 'NOBUILD' if b!=b'0' else 'caught' if r.returncode else 'NOT CAUGHT', name, flush=True)
    finally: open(X+'/'+f,'w').write(s)
sh('make -s -j2 san-objs')
