import os,pty,sys,time,select,pyte,json
# drive.py KEYS-JSON: homeros -t in a pty 50x160; keys is a list of [bytes-str, wait]
S='/tmp/shot'
env=dict(os.environ,XDG_CONFIG_HOME=S+'/cfg',XDG_STATE_HOME=S+'/state',TERM='xterm-256color',COLORTERM='truecolor')
os.chdir(S+'/w')
pid,fd=pty.fork()
if pid==0:
    import fcntl,termios,struct
    os.execve('/home/claude/pl/build/san/homeros',['homeros','-t','q.sql'],env)
import fcntl,termios,struct
fcntl.ioctl(fd,termios.TIOCSWINSZ,struct.pack('HHHH',40,120,0,0))
scr=pyte.Screen(120,40); st=pyte.ByteStream(scr)
def pump(t):
    end=time.time()+t
    while time.time()<end:
        r,_,_=select.select([fd],[],[],0.05)
        if r:
            try:
                d=os.read(fd,65536); open("/tmp/raw.log","ab").write(d); st.feed(d)
            except OSError: return
pump(2)
for k,w in json.loads(sys.argv[1]):
    os.write(fd,k.encode()); pump(w)
for i,l in enumerate(scr.display[:int(sys.argv[2]) if len(sys.argv)>2 else 40]): print(l.rstrip())
print('cursor',scr.cursor.y,scr.cursor.x)
os.kill(pid,9)
