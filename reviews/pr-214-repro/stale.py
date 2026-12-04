# reviewer's: in the real editor, after :bd of a PostgreSQL-connected buffer, is a new plain .sql buffer checked as T-SQL?
import os, pty, select, time, sys, fcntl, termios, struct, shutil, re
d='/tmp/stale'; shutil.rmtree(d, ignore_errors=True); os.makedirs(d+'/homeros'); os.makedirs(d+'/p')
Q="select a || b from t fetch first 1 rows only\n"
open(d+'/homeros/sql','w').write("p pg 127.0.0.1 u db\ndir %s/p p\n"%d); os.chmod(d+'/homeros/sql',0o600)
open(d+'/p/a.sql','w').write(Q); open(d+'/a.sql','w').write(Q)
for i in range(8): open(d+'/x%d.sql'%i,'w').write(Q)
pid, fd = pty.fork()
if pid == 0:
    os.chdir(d); os.environ.update(TERM='xterm-256color',HOME=d,XDG_STATE_HOME=d,XDG_CONFIG_HOME=d)
    os.execv(sys.argv[1],[sys.argv[1],'p/a.sql'])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH',24,140,0,0))
def drain(q):
    out=b''; t0=time.time()
    while time.time()-t0<q:
        if select.select([fd],[],[],0.02)[0]: out+=os.read(fd,65536)
    return out
def step(keys,label):
    os.write(fd,keys); drain(1.0)
    os.write(fd,b':Format\r'); o=drain(0.6); os.write(fd,b'u'); drain(0.3)
    print('%-34s :Format keeps the statement as written (T-SQL): %s'%(label, b'written' in o))
drain(1.5); step(b'','p/a.sql (pg folder)')
step(b':e a.sql\r','a.sql (no connection, T-SQL)')
step(b':bd 1\r',':bd 1 (still a.sql)')
for i in range(8): step(b':e x%d.sql\r'%i,'x%d.sql (no connection)'%i)
os.write(fd,b':qa!\r'); time.sleep(0.3)
