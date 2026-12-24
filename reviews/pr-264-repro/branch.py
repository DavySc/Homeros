import sys, os; sys.path.insert(0,'/tmp/rv')
from pty1 import run, screen
H='build/san/homeros'
for name,E in (('no clangd',{'XDG_STATE_HOME':'/tmp/rv/fl/.st','HOME':'/tmp/rv/fl'}),('a clangd on PATH',{'XDG_STATE_HOME':'/tmp/rv/fl/.st','HOME':'/tmp/rv/fl','PATH':'/tmp/rv/lspt/bin:'+os.environ['PATH']})):
    s=screen(run([H,'add.c'],[],env=E,cols=100),cols=100).splitlines()
    print(name,'|',s[-2].strip()); print('   ',s[-1])
