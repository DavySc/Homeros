import subprocess,sys,os
os.chdir('/tmp/r215p')
env=dict(os.environ,PATH='/tmp/tools-env/bin:'+os.environ['PATH'])
for l in open(sys.argv[1]):
    l=l.rstrip('\n')
    if not l or l.startswith('#'): continue
    name,target,prep,file,old,new=l.split('~',5)
    old=old.replace('¶','\n'); new=new.replace('¶','\n')
    s=open(file).read()
    if s.count(old)!=1: print('BROKEN',name,flush=True); continue
    open(file,'w').write(s.replace(old,new))
    r=subprocess.run('make -s '+target,shell=True,env=env,capture_output=True,text=True,stdin=subprocess.DEVNULL)
    out=r.stdout+r.stderr
    open(file,'w').write(s)
    why=[x for x in out.split('\n') if 'CHECK' in x or 'not ' in x or 'error' in x.lower() or 'FAIL' in x][:2]
    print('caught' if r.returncode else 'NOT CAUGHT',name,'|',' / '.join(why)[:200],flush=True)
