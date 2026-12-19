import sys, os; sys.path.insert(0,'/tmp/rv')
from pty1 import run, screen
H='build/san/homeros'
E={'XDG_STATE_HOME':'/tmp/rv/lspt/state2','HOME':'/tmp/rv/lspt','PATH':'/tmp/rv/lspt/bin:'+os.environ['PATH']}
E0={'XDG_STATE_HOME':'/tmp/rv/lspt/state2','HOME':'/tmp/rv/lspt'}
run([H,'a.c'],['ohello\x1b'],kill=True,env=E)
print('--- after a crash, a clangd on PATH'); print(screen(run([H,'a.c'],[],env=E)).splitlines()[-1])
run([H,'a.c'],['ohello\x1b'],kill=True,env=E0)
print('--- after a crash, no clangd'); print(screen(run([H,'a.c'],[],env=E0)).splitlines()[-1])
print('--- a new file, no clangd'); print(screen(run([H,'new.c'],[],env=E0)).splitlines()[-1])
print('--- :e b.c then :e notes.txt'); open('notes.txt','w').write('x\n'); print(screen(run([H,'a.c'],[':e notes.txt\r'],env=E0)).splitlines()[-1])
