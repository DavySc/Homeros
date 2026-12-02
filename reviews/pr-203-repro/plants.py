import subprocess, sys, os, time
X='/home/claude/x203'
env=dict(os.environ, PATH='/home/claude/tools-env/bin:'+os.environ['PATH'])
def sh(c, t=900):
    try: return subprocess.run(c, shell=True, cwd=X, capture_output=True, env=env, timeout=t)
    except subprocess.TimeoutExpired: return None
files={'a':'src/org/agenda.c','v':'src/org/view.c'}
orig={k:open(os.path.join(X,f)).read() for k,f in files.items()}
only=sys.argv[1:] 
for i,line in enumerate(open('mine.txt').read().split('\n')):
    if not line: continue
    if only and str(i+1) not in only: continue
    parts=line.replace('\\|','\x00').split('|')
    k,name,old,new=[p.replace('\x00','|').replace('\\n','\n').replace('\\\n','\\n') for p in parts]
    s=orig[k]
    if s.count(old)!=1:
        print(i+1,'BROKEN',s.count(old),name,flush=True); continue
    open(os.path.join(X,files[k]),'w').write(s.replace(old,new))
    try:
        r=sh('make -s -j2 san-objs 2>&1 | grep -c " error"')
        if r.stdout.strip()!=b'0': print(i+1,'NOBUILD',name,flush=True); continue
        res=[]
        r=sh('bash /tmp/t-oa.sh'); res.append('unit' if r is None or r.returncode else '')
        r=sh('bash /tmp/t-ov.sh'); res.append('view' if r is None or r.returncode else '')
        if k=='a' and not any(res):
            sh('bash /tmp/oadrv.sh')
            r=sh('python3 tools/org_agenda.py build/san/org_agenda_drv 500 1'); res.append('conform' if r is None or r.returncode else '')
        res=[x for x in res if x]
        print(i+1,'caught by '+','.join(res) if res else 'SURVIVES',name,flush=True)
    finally:
        open(os.path.join(X,files[k]),'w').write(orig[k])
sh('make -s -j2 san-objs')
