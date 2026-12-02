import subprocess, sys, os, glob
X='/home/claude/x203'
env=dict(os.environ, PATH='/home/claude/tools-env/bin:'+os.environ['PATH'])
def sh(c, t=1800, cwd=X): return subprocess.run(c, shell=True, cwd=cwd, capture_output=True, env=env, timeout=t)
dirs=' '.join(sorted(glob.glob('/home/claude/r2/c5/p*')))
f='src/org/agenda.c'; orig=open(os.path.join(X,f)).read()
for i,line in enumerate(open('/home/claude/r2/mine.txt').read().split('\n')):
    if str(i+1) not in sys.argv[1:]: continue
    parts=line.replace('\\|','\x00').split('|')
    k,name,old,new=[p.replace('\x00','|').replace('\\n','\n') for p in parts]
    assert orig.count(old)==1
    open(os.path.join(X,f),'w').write(orig.replace(old,new))
    try:
        sh('make -s -j3 san-objs; bash /tmp/oadrv.sh')
        o='/home/claude/r2/o7/p%d'%(i+1); os.makedirs(o+'/build',exist_ok=True)
        print(i+1,name,'|',sh('python3 '+X+'/tools/org_agenda.py '+X+'/build/san/org_agenda_drv '+dirs+' 2>&1 | grep -A2 "agenda-fail\\|differ" | cut -c1-150',cwd=o).stdout.decode(),flush=True)
    finally: open(os.path.join(X,f),'w').write(orig)
sh('make -s -j3 san-objs; bash /tmp/oadrv.sh')
