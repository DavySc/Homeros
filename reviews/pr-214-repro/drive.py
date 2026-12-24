# usage: drive.py FILE.sql open|subst|scroll|type|undo ; binaries: the PR build (homeros-gcc) and the same build without the "sql" row of lsp.c's table (homeros-nolint).
# For the formatted file the pattern was :%s/select/SELECT/g.
import os, pty, select, time, sys, fcntl, termios, struct, shutil, statistics
def run(binary, src, keys, settle=1.0):
    d='/tmp/drv'; shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    f=os.path.join(d,'a.sql'); shutil.copy(src,f)
    pid, fd = pty.fork()
    if pid == 0:
        os.environ['TERM']='xterm-256color'; os.environ['HOME']=d; os.environ['XDG_STATE_HOME']=d
        os.execv(binary,[binary,f])
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH',50,160,0,0))
    def drain(q):
        out=b''; last=time.time()
        while time.time()-last<q:
            if select.select([fd],[],[],0.05)[0]:
                try: b=os.read(fd,65536)
                except OSError: return out,True
                if not b: return out,True
                out+=b; last=time.time()
        return out,False
    drain(settle)
    t0=time.time()
    os.write(fd,keys)
    os.write(fd,b'\x1b:q!\r')
    out=b''
    while True:
        try: b=os.read(fd,65536)
        except OSError: break
        if not b: break
        out+=b
    t=time.time()-t0
    os.waitpid(pid,0)
    return t,len(out)
if __name__=='__main__':
    src=sys.argv[1]; name=sys.argv[2]
    K={'subst':b':%s/SELECT/select/g\r','scroll':b'G'+b'k'*400,'type':b'Go'+b'select a from t where b = 1 '*10,'undo':b':%s/SELECT/select/g\ru','fmt':b':Format\r','open':b''}[name]
    res={'lint':[], 'nolint':[]}
    for i in range(5):
        for b,k in (('homeros-gcc','lint'),('homeros-nolint','nolint')):
            t,n=run('/home/claude/harness/'+b,src,K); res[k].append(t)
    for k,v in res.items(): print(name,k,'median %.0f ms (%.0f-%.0f)'%(statistics.median(v)*1e3,min(v)*1e3,max(v)*1e3))
