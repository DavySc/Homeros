#!/usr/bin/env python3
# usage: plant.py plantsfile [filter]  -- in a worktree: apply each plant in place, rebuild, run test_git, restore
import sys, subprocess, os, time
lines=[l.rstrip('\n') for l in open(sys.argv[1]) if l.strip() and not l.startswith('#')]
flt=sys.argv[2] if len(sys.argv)>2 else 'test TESTS=git~'
T=os.environ.get('T','git')
link=open('link.sh').read().strip().replace('test_git','test_'+T)
for l in lines:
    if flt not in l: continue
    name,target,prep,file,old,new=l.split('~',5)
    new=new[:-1] if new.endswith('~') else new
    old=old.replace('¶','\n'); new=new.replace('¶','\n')
    s=open(file).read()
    if s.count(old)!=1: print('BROKEN',name,flush=True); continue
    open(file,'w').write(s.replace(old,new))
    try:
        t=time.time()
        b=subprocess.run('make -s build/san/homeros && '+link,shell=True,capture_output=True,text=True)
        if b.returncode: print('BUILD FAILS',name,(b.stderr or '')[-300:],flush=True); continue
        try:
            r=subprocess.run('./build/san/test_'+T,shell=True,capture_output=True,text=True,timeout=900)
            out=(r.stderr+r.stdout).strip().split('\n')
            why=next((x for x in out if x.strip()),'')[:110]
            print(('caught    ' if r.returncode else 'NOT CAUGHT'),name,'|',why if r.returncode else '','(%ds)'%(time.time()-t),flush=True)
        except subprocess.TimeoutExpired: print('TIMEOUT   ',name,flush=True)
    finally:
        open(file,'w').write(s)
