import subprocess, os
X='/home/claude/x203'
env=dict(os.environ, PATH='/home/claude/tools-env/bin:'+os.environ['PATH'])
def sh(c,t=1500): return subprocess.run(c, shell=True, cwd=X, capture_output=True, timeout=t, env=env)
L=[l for l in open(X+'/tests/plants/org-agenda.txt',encoding='utf-8').read().split('\n') if l and l[0]!='#']
L+=[l for l in open(X+'/tests/plants/keys.txt',encoding='utf-8').read().split('\n') if 'cit stamps CLOSED in UTC' in l or 'copies three of its four' in l]
for i,l in enumerate(L):
    name,target,prep,f,old,new=l.split('~',5)
    old,new=old.replace('¶','\n'),new.replace('¶','\n')
    s=open(X+'/'+f).read()
    assert s.count(old)==1
    open(X+'/'+f,'w').write(s.replace(old,new))
    try:
        if 'TESTS=org_agenda' in target or 'TESTS=org_view' in target:
            b=sh('make -s -j2 san-objs 2>&1 | grep -c " error"').stdout.strip()
            r=sh('bash /tmp/t-oa.sh' if 'org_agenda' in target else 'bash /tmp/t-ov.sh')
            print(i+1, 'NOBUILD' if b!=b'0' else 'caught' if r.returncode else 'NOT CAUGHT', name, flush=True)
        else:
            r=sh('make -s '+target)
            print(i+1, 'caught' if r.returncode else 'NOT CAUGHT', name, '|', r.stdout.decode(errors='replace')[-300:].replace('\n',' / '), flush=True)
    finally: open(X+'/'+f,'w').write(s)
sh('make -s -j2 san-objs')
