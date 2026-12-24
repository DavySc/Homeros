import sys,subprocess
name,old,new=sys.argv[1],sys.argv[2].replace('¶','\n'),sys.argv[3].replace('¶','\n')
p='src/wl/wl.c'; s=open(p).read(); assert s.count(old)==1,name
open(p,'w').write(s.replace(old,new))
r=subprocess.run('make -s test TESTS=wl',shell=True,capture_output=True,text=True,stdin=subprocess.DEVNULL)
open(p,'w').write(s)
out=r.stdout+r.stderr
why=[l for l in out.splitlines() if 'CHECK(' in l or 'FAIL' in l][:1]
print(name,'->','CAUGHT' if r.returncode else 'not caught',why, flush=True)
