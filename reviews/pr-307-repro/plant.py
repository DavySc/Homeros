#!/usr/bin/env python3
# plant.py COPY FILE [SUBSTR]: each plant line of FILE (name~target~~file~old~new) applied in COPY, its target run; caught = target fails
import sys,subprocess,os
copy,f=sys.argv[1],sys.argv[2]; sub=sys.argv[3] if len(sys.argv)>3 else ''
env=dict(os.environ); env['PATH']=copy+'/tools-env/bin:/usr/bin:/bin:'+env['PATH']; env['XDG_RUNTIME_DIR']='/tmp'
for l in open(f,encoding='utf-8'):
    l=l.rstrip('\n')
    if not l or l.startswith('#') or sub not in l: continue
    name,target,_,path,old,new=l.split('~',5)
    old=old.replace('¶','\n'); new=new.replace('¶','\n')
    p=os.path.join(copy,path); s=open(p,encoding='utf-8').read()
    if s.count(old)!=1: print('NOAPPLY',s.count(old),name); continue
    open(p,'w',encoding='utf-8').write(s.replace(old,new))
    try:
        r=subprocess.run('make -s '+target,shell=True,cwd=copy,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=1500)
        out=r.stdout.decode('utf-8','replace').strip().splitlines()
        chk=[x for x in out if 'CHECK' in x or 'ERROR' in x or x.startswith('key ')]; print('caught' if r.returncode else 'MISSED',name,'|',(chk[0] if chk else ' / '.join(out[-3:]))[:150] if r.returncode else '')
    finally:
        open(p,'w',encoding='utf-8').write(s)
    sys.stdout.flush()
