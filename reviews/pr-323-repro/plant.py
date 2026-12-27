# every plant applies once; then each "test TESTS=org" plant on src/org/org.c: compile org.c alone, link test_org, run
import sys, os, subprocess, re
from concurrent.futures import ThreadPoolExecutor
P='/home/claude/pr323'; W='/home/claude/rv/pl'
CC=("gcc -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude -Isrc/org -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -c").split()
link=open(W+'/link.cmd').read().replace('$t','org').split()
plants=[]
for f in sys.argv[2].split(','):
    for i,l in enumerate(open(f,encoding='utf-8').read().split('\n')):
        if not l or l.startswith('#'): continue
        x=l.split('~',5)
        if len(x)<6: print('short',f,i+1); continue
        plants.append((f,i+1,x[0],x[1],x[3],x[4].replace('¶','\n'),x[5].replace('¶','\n')))
bad=0
for f,i,name,tgt,file,old,new in plants:
    c=open(P+'/'+file,encoding='utf-8').read().count(old)
    if c!=1: bad+=1; print('APPLIES %d times: %s:%d %s'%(c,f,i,name))
print('%d plants, %d do not apply once'%(len(plants),bad))
if sys.argv[1]=='apply': sys.exit()
pat=sys.argv[3] if len(sys.argv)>3 else ''
todo=[p for p in plants if p[3]=='test TESTS=org' and p[4]=='src/org/org.c' and pat in p[2]]
other=[p for p in plants if p[3].startswith('test') and p not in todo and pat in p[2]]
print('to run',len(todo),'not run here',[(p[1],p[3],p[4]) for p in other])
def run(p):
    f,i,name,tgt,file,old,new=p; d='%s/%d'%(W,i); os.makedirs(d,exist_ok=True)
    src=open(P+'/src/org/org.c',encoding='utf-8').read().replace(old,new)
    open(d+'/org.c','w',encoding='utf-8').write(src)
    r=subprocess.run(CC+['-o',d+'/org.o',d+'/org.c'],cwd=P,capture_output=True)
    if r.returncode: return (i,name,'NOCOMPILE '+r.stderr.decode()[-300:])
    l=[a if a!='build/san/o/src/org/org.o' else d+'/org.o' for a in link]; l[l.index('-o')+1]=d+'/test_org'
    r=subprocess.run(l,cwd=P,capture_output=True)
    if r.returncode: return (i,name,'NOLINK '+r.stderr.decode()[-300:])
    try: r=subprocess.run([d+'/test_org'],cwd=P,capture_output=True,timeout=900)
    except subprocess.TimeoutExpired: return (i,name,'caught (timeout)')
    os.remove(d+'/test_org'); os.remove(d+'/org.o')
    return (i,name,'caught' if r.returncode else 'MISSED')
with ThreadPoolExecutor(int(os.environ.get('J','3'))) as ex:
    res=list(ex.map(run,todo))
for i,name,s in res:
    if s!='caught': print(i,name,s)
print('caught %d of %d'%(sum(s.startswith('caught') for _,_,s in res),len(res)))
