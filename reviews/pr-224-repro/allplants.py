import subprocess,sys
for l in open('tests/plants/wl.txt'):
    l=l.rstrip('\n')
    if not l or l.startswith('#'): continue
    name,target,prep,f,old,new=l.split('~',5)
    old=old.replace('¶','\n'); new=new.replace('¶','\n')
    s=open(f).read(); assert s.count(old)==1,name
    open(f,'w').write(s.replace(old,new))
    r=subprocess.run('('+(prep+' && ' if prep else '')+'make -s '+target+') >/tmp/plant.out 2>&1',shell=True,stdin=subprocess.DEVNULL)
    subprocess.run('pkill -x sway; pkill -x wtype; pkill -x weston',shell=True)
    open(f,'w').write(s)
    out=open('/tmp/plant.out',errors='replace').read()
    why=[x for x in out.splitlines() if 'CHECK(' in x or 'FAIL' in x][:1]
    print('caught    ' if r.returncode and why else ('OTHER     ' if r.returncode else 'NOT CAUGHT'),name,why,flush=True)
print('END',flush=True)
