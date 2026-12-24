import subprocess, sys, os
X='/home/claude/x203'
env=dict(os.environ, PATH='/home/claude/tools-env/bin:'+os.environ['PATH'], ZZ_OFF='1', ZZ_BLANK='1')
def sh(c, t=1800): return subprocess.run(c, shell=True, cwd=X, capture_output=True, env=env, timeout=t)
f='src/org/agenda.c'; orig=open(os.path.join(X,f)).read()
for i,line in enumerate(open('mine.txt').read().split('\n')):
    if str(i+1) not in sys.argv[1:]: continue
    parts=line.replace('\\|','\x00').split('|')
    k,name,old,new=[p.replace('\x00','|').replace('\\n','\n') for p in parts]
    open(os.path.join(X,f),'w').write(orig.replace(old,new))
    try:
        sh('make -s -j2 san-objs; bash /tmp/zzdrv.sh; bash /tmp/oadrv.sh')
        a=sh('python3 tools/org_agenda.py build/san/org_agenda_drv 4000 77 | tail -1').stdout.decode().strip()
        b=sh('python3 tools/zz2_agenda.py build/san/zz_agenda_drv 4000 78 | tail -1').stdout.decode().strip()
        print(i+1,name,'| author gen 4000:',a,'| mine 4000:',b,flush=True)
    finally: open(os.path.join(X,f),'w').write(orig)
sh('make -s -j2 san-objs; bash /tmp/zzdrv.sh; bash /tmp/oadrv.sh')
