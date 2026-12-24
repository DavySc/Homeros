import subprocess, sys, os, glob
X='/home/claude/x203'; R=os.getcwd()
env=dict(os.environ, PATH='/home/claude/tools-env/bin:'+os.environ['PATH'])
def sh(c, t=1800): return subprocess.run(c, shell=True, cwd=X, capture_output=True, env=env, timeout=t)
dirs=' '.join(sorted(glob.glob(R+'/crafted/*')))
print('head:', sh('python3 tools/org_agenda.py build/san/org_agenda_drv '+dirs+' | cut -c1-200').stdout.decode(), flush=True)
f='src/org/agenda.c'; orig=open(os.path.join(X,f)).read()
for i,line in enumerate(open('mine.txt').read().split('\n')):
    if str(i+1) not in sys.argv[1:]: continue
    parts=line.replace('\\|','\x00').split('|')
    k,name,old,new=[p.replace('\x00','|').replace('\\n','\n') for p in parts]
    open(os.path.join(X,f),'w').write(orig.replace(old,new))
    try:
        sh('make -s -j2 san-objs; bash /tmp/oadrv.sh')
        print(i+1,name,'|',sh('python3 tools/org_agenda.py build/san/org_agenda_drv '+dirs+' 2>&1 | grep -o "agenda-fail-[0-9]*: line [0-9]*\\|[0-9]* differ\\|ERROR: [A-Za-z-]*" | tr "\\n" " "').stdout.decode(),flush=True)
    finally: open(os.path.join(X,f),'w').write(orig)
sh('make -s -j2 san-objs; bash /tmp/zzdrv.sh; bash /tmp/oadrv.sh')
