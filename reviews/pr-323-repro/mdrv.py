# for each of my plants: a driver with it, then org_conform's modes at seed 1 (what make check runs), and my own texts against the head's driver
import sys, os, subprocess
P='/home/claude/pr323'; W='/home/claude/rv/pl'
CC=("gcc -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude -Isrc/org -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -c").split()
link=open(W+'/drv.cmd').read().split()
env=dict(os.environ,TZ='UTC')
for l in open('/home/claude/rv/mine.txt',encoding='utf-8').read().split('\n'):
    if not l: continue
    x=l.split('~',5); num=x[0].split(':')[0].split()[1]
    if num not in sys.argv[1].split(','): continue
    d=W+'/m'+num; os.makedirs(d,exist_ok=True)
    open(d+'/org.c','w',encoding='utf-8').write(open(P+'/src/org/org.c',encoding='utf-8').read().replace(x[4].replace('¶','\n'),x[5].replace('¶','\n')))
    assert subprocess.run(CC+['-o',d+'/org.o',d+'/org.c'],cwd=P).returncode==0
    L=[a if a!='build/san/o/src/org/org.o' else d+'/org.o' for a in link]; L[L.index('-o')+1]=d+'/org_drv'
    assert subprocess.run(L,cwd=P).returncode==0
    out=[]
    for mode in sys.argv[2].split(','):
        r=subprocess.run(['python3','tools/org_conform.py']+([mode] if mode!='-' else [])+[d+'/org_drv','1000' if mode=='-t' else '2000','1'],cwd=P,capture_output=True,env=env)
        out.append('%s:%s'%(mode,'caught' if r.returncode else 'missed'))
    print(x[0],' '.join(out),flush=True)
