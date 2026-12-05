import os, pty, select, time, sys, fcntl, termios, struct, shutil, re
d='/tmp/live'; shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
f=os.path.join(d,'a.sql'); open(f,'w').write(sys.argv[2] if len(sys.argv)>2 else 'select mycol from t\n')
pid, fd = pty.fork()
if pid == 0:
    os.environ['TERM']='xterm-256color'; os.environ['HOME']=d; os.environ['XDG_STATE_HOME']=d
    os.execv(sys.argv[1],[sys.argv[1],f])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('HHHH',24,120,0,0))
def drain(q):
    out=[]; t0=time.time()
    while time.time()-t0<q:
        if select.select([fd],[],[],0.02)[0]:
            b=os.read(fd,65536); out.append((time.time()-t0,b))
    return out
def txt(b): return re.sub(rb'\x1b\[[0-9;:?]*[a-zA-Z]',b' ',b).decode('utf8','replace')
o=drain(1.0); print('open: caps shown:', any(b'caps' in b for _,b in o), '| sign/any diag text:', [txt(b)[:0] for _,b in o][:0])
os.write(fd,b':s/mycol/MyCol/\r')
o=drain(1.5)
for t,b in o: print('  %.0f ms: %d bytes, caps: %s'%(t*1e3,len(b),b'caps' in b))
os.write(fd,b'K'); o=drain(0.5); print('K:', ' '.join(txt(b) for _,b in o)[-200:].strip())
os.write(fd,b'gd'); o=drain(0.5); print('gd:', ' '.join(txt(b) for _,b in o)[-200:].strip())
os.write(fd,b':q!\r'); time.sleep(0.3)
