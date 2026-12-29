# nv.py TEXT STEP...: the same in Neovim 0.13 through a terminal (steps in raw bytes with \x escapes)
import os,pty,sys,time,select,tempfile
d=tempfile.mkdtemp(); f=d+'/c.txt'; open(f,'w').write(sys.argv[1].encode().decode('unicode_escape'))
nv='/tmp/nv13/nvim-linux-x86_64/bin/nvim'
pid,fd=pty.fork()
if pid==0:
    os.environ['TERM']='xterm'; os.execv(nv,[nv,'--clean','-n',f])
def rd(t):
    e=time.time()+t
    while time.time()<e:
        r,_,_=select.select([fd],[],[],0.1)
        if r:
            try: os.read(fd,65536)
            except OSError: return
rd(1.5)
for k in sys.argv[2:]:
    os.write(fd,k.encode().decode('unicode_escape').encode('latin1')); rd(0.5)
os.write(fd,b'\x1b:w\r'); rd(0.6); os.write(fd,b':qa!\r'); rd(0.6)
print(repr(open(f).read()))
