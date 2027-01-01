# site.py BIN FILE LINE WORD RUNS: the member popup after the . or -> alone, then one letter
import sys,re,time; from ed import Ed; from meas_lib import rows,settle
b,f,ln,w,n=sys.argv[1],sys.argv[2],int(sys.argv[3]),sys.argv[4],int(sys.argv[5])
l=open(f).read().split('\n')[ln-1]; m=re.search(r'(\.|->)'+w+r'\b',l); c0=m.start(); mem=m[1]
e=Ed('/home/claude/rv/homeros-'+b,f,'/tmp/leveldb','site'+b); e.pump(12,quiet=5)
for i in range(n):
    e.keys(':%d\r'%ln,.2); e.keys('zt',.1); e.keys('0',.1); e.keys('%dl'%c0,.1); e.keys('C',.2)
    for ch in mem: e.keys(ch,.05)
    r0=settle(e,e.scr.cursor.x); xw=e.scr.cursor.x; e.keys(w[0],.05); r1=settle(e,xw)
    print(b,ln,w,r0[:3],r1[:3],flush=True); e.keys('\x1b',.2); e.keys('u',.3)
e.close()
