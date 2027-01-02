# a Homeros terminal session on a pty with a pyte screen
import os,pty,select,struct,fcntl,termios,time,re,pyte,shutil
class Ed:
    def __init__(s,binp,f,cwd,tag,rows=50,cols=150):
        H='/tmp/rvh-'+tag; shutil.rmtree(H,1); os.makedirs(H)
        env=dict(os.environ,PATH='/usr/bin:/bin',TERM='xterm-256color',XDG_CONFIG_HOME=H+'/cfg',XDG_STATE_HOME=H+'/state',XDG_CACHE_HOME=H+'/cache',HOME=H)
        s.pid,s.fd=pty.fork()
        if s.pid==0: os.chdir(cwd); os.execve(binp,[binp,'-t',f],env)
        fcntl.ioctl(s.fd,termios.TIOCSWINSZ,struct.pack('HHHH',rows,cols,0,0))
        s.scr=pyte.Screen(cols,rows); s.st=pyte.ByteStream(s.scr)
    def pump(s,t,quiet=None):
        end=time.time()+t; last=time.time()
        while time.time()<end:
            if select.select([s.fd],[],[],.05)[0]:
                try: s.st.feed(re.sub(rb'4:\d',b'4',re.sub(rb';?58:[\d:]+',b'',os.read(s.fd,1<<16))))
                except OSError: return
                last=time.time()
            elif quiet and time.time()-last>quiet: return
    def keys(s,k,t=.3,quiet=None):
        os.write(s.fd,k if isinstance(k,bytes) else k.encode()); s.pump(t,quiet)
    def close(s):
        try: os.write(s.fd,b'\x1b\x1b:qa!\r'); s.pump(.5); os.close(s.fd); os.waitpid(s.pid,0)
        except Exception: pass
