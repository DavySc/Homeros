import random, subprocess, sys, glob
random.seed(int(sys.argv[1])); N=int(sys.argv[2])
files={ '': glob.glob('/home/claude/corpus/*.sql'), 'pg': glob.glob('/home/claude/corpus/pg/*.sql')}
lines={k:[l for f in v for l in open(f,'rb').read().split(b'\n')] for k,v in files.items()}
B='/tmp/bombus.san'; OLD='/home/claude/bombus/old/build/bombus.exe'
bad=0; diff=0; nonidem=0
def run(exe,args,inp):
    return subprocess.run([exe,'-q']+args+['-'],input=inp,capture_output=True)
for i in range(N):
    d=random.choice(['','pg','db2']); src=lines['pg' if d=='pg' else '']
    a=random.randrange(len(src)); n=random.randint(1,40)
    t=b'\n'.join(src[a:a+n])
    m=random.random()
    if m<0.3:  # byte mutation
        t=bytearray(t)
        for _ in range(random.randint(1,4)):
            if t: t[random.randrange(len(t))]=random.choice(b"(),;'\"[]\n\r -/*\x00\xff ab")
        t=bytes(t)
    elif m<0.5: t=b'\r\n'.join(t.split(b'\n'))
    args=['--dialect',d] if d else []
    r=run(B,args,t)
    if r.returncode not in (0,1) or b'runtime error' in r.stderr or b'Sanitizer' in r.stderr:
        bad+=1; open('/home/claude/scratch/bad%d_%s.sql'%(i,d),'wb').write(t); print('BAD',i,d,r.returncode,r.stderr[:300]); continue
    r2=run(B,args,r.stdout)
    if r2.stdout!=r.stdout:
        nonidem+=1; open('/home/claude/scratch/nonidem%d_%s.sql'%(i,d),'wb').write(t)
    o=run(OLD,args,t)
    if o.stdout!=r.stdout: diff+=1; open('/home/claude/scratch/diff%d_%s.sql'%(i,d),'wb').write(t)
print('cases',N,'bad',bad,'not idempotent',nonidem,'differ from old',diff)
