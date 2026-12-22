import sys,subprocess
# plant.py PLANTFILE PATTERN: apply each matching plant in /home/claude/pl, run t.sh, restore
pf,pat=sys.argv[1],sys.argv[2]
W='/home/claude/pl'
for ln in open(pf,encoding='utf-8'):
    ln=ln.rstrip('\n')
    if pat not in ln or not ln or ln.startswith('#'): continue
    f=ln.split('~',5)
    path=W+'/'+f[3]; old=f[4].replace('¶','\n'); new=f[5].replace('¶','\n')
    src=open(path,encoding='utf-8').read()
    if src.count(old)!=1: print('APPLIES',src.count(old),'times:',f[0]); continue
    open(path,'w',encoding='utf-8').write(src.replace(old,new))
    try:
        r=subprocess.run(['/home/claude/rv/t.sh',W],capture_output=True,text=True)
    finally:
        open(path,'w',encoding='utf-8').write(src)
    print('CAUGHT' if r.returncode else 'MISSED', r.returncode, f[0], flush=True)
