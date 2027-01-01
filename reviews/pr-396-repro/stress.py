# random typing with real clangd under ASan+UBSan: any sanitizer report or early exit is a finding
import sys,random,os,time; from ed import Ed
seed=int(sys.argv[1]); random.seed(seed)
f='/tmp/leveldb/db/version_set.cc'
os.environ['ASAN_OPTIONS']='detect_leaks=0:log_path=/tmp/stress-asan.%d'%seed; os.environ['UBSAN_OPTIONS']='print_stacktrace=1:halt_on_error=1:log_path=/tmp/stress-ubsan.%d'%seed
e=Ed('/home/claude/rv/homeros-san',f,'/tmp/leveldb','st%d'%seed); e.pump(15,quiet=6)
A=list('abcdefgilmnoprstuvVSO_')+['.','->','::','\x7f','\x7f','\x7f','\x0e','\x10','\x19','\x13','\x00',' ','(',')',';','\x05','\t']
n=0
for r in range(int(sys.argv[2])):
    e.keys('\x1b',.05); e.keys(':%d\r'%random.randint(100,1400),.1); e.keys(random.choice(['o','A','O','cc','ea']),.1)
    for k in range(random.randint(3,25)):
        e.keys(random.choice(A),random.choice([.01,.03,.08,.2,.5])); n+=1
    try: p,_=os.waitpid(e.pid,os.WNOHANG)
    except ChildProcessError: p=1
    if p: print('EDITOR EXITED at round',r); break
else: print('alive after',n,'keys')
print('\n'.join(l.rstrip() for l in e.scr.display[-3:]))
e.close()
