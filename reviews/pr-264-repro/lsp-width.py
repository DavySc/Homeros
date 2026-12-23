import sys; sys.path.insert(0,'/tmp/rv')
from pty1 import run, screen
H='build/san/homeros'
E={'XDG_STATE_HOME':'/tmp/rv/lspt/state','HOME':'/tmp/rv/lspt'}
print('--- plain open'); print(screen(run([H,'a.c'],[],env=E))[-400:])
print('--- 60 columns'); print(screen(run([H,'a.c'],[],env=E,cols=60),cols=60)[-300:])
# crash with an unsaved change, then reopen
run([H,'a.c'],['ohello\x1b'],kill=True,env=E)
print('--- after a crash'); print(screen(run([H,'a.c'],[],env=E))[-400:])
