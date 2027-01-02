# drive.py BIN FILE WAIT_S GAP_MS KEYS...: open FILE in the terminal editor, wait, type each KEYS argument a key at a time GAP apart (an argument "~N" waits N ms), print the server log since the first key and the final screen
import re,os,sys,time,select,json,pty,struct,fcntl,termios,pyte
B,F,WAIT,GAP=sys.argv[1:5]; KEYS=sys.argv[5:]; GAP=float(GAP)/1000
H=os.environ.get("RVH","/tmp/rvh"); os.makedirs(H,exist_ok=True)
import shutil; shutil.rmtree(H,1); os.makedirs(H); LOG=H+"/log"
if os.path.exists(LOG): os.remove(LOG)
env=dict(os.environ,LOG=LOG,PATH="/home/claude/rv/bin:"+os.environ["PATH"],TERM="xterm-256color",XDG_CONFIG_HOME=H+"/cfg",XDG_STATE_HOME=H+"/state",XDG_CACHE_HOME=H+"/cache")
os.chdir(os.path.dirname(F))
pid,fd=pty.fork()
if pid==0: os.execve(B,[B,"-t",F],env)
R,C=int(os.environ.get("ROWS","30")),int(os.environ.get("COLS","100"))
fcntl.ioctl(fd,termios.TIOCSWINSZ,struct.pack("HHHH",R,C,0,0))
scr=pyte.Screen(C,R); st=pyte.ByteStream(scr)
def pump(t):
    end=time.time()+t
    while True:
        r=end-time.time()
        if r<=0: break
        if select.select([fd],[],[],r)[0]:
            global seen
            try: st.feed(re.sub(rb';?58:2::\d+:\d+:\d+',b'',os.read(fd,1<<16)).replace(b'4:3',b'4'))
            except OSError: return
            if WANT and seen is None and tkey and any(WANT.search(l) for l in scr.display): seen=time.time()
WANT=re.compile(os.environ['WANT']) if os.environ.get('WANT') else None; seen=None; tkey=None
pump(float(WAIT))
t0=time.time()
for k in KEYS:
    if k.startswith("~"): pump(float(k[1:])/1000); continue
    k=k.encode().decode("unicode_escape")
    for c in k:
        if c==os.environ.get('MKEY') and tkey is None: tkey=time.time()
        os.write(fd,c.encode("latin1")); pump(GAP)
pump(float(os.environ.get("END","2")))
ids=set()
for l in open(LOG) if os.path.exists(LOG) else []:
    x=json.loads(l)
    if x[3] in("textDocument/completion","textDocument/signatureHelp"): ids.add(x[2])
    if x[3]=="$/cancelRequest" and x[6]["id"] not in ids: continue
    if x[3] is None and x[2] not in ids: continue
    if x[0]>=t0 and (x[3] in("textDocument/completion","$/cancelRequest","textDocument/signatureHelp") or (x[3] is None and x[1]=="<")): print("%7.0f %s id=%s %s %s %s %s"%(1000*(x[0]-t0),x[1],x[2],x[3] or "answer",x[4] or "",x[5] or "",x[6] or ""))
if WANT: print("MEASURED %s"%(round(1000*(seen-tkey)) if seen else None))
print("\n".join(l.rstrip() for l in scr.display if l.strip() or os.environ.get("FULL")))
os.write(fd,b"\x1b\x1b:qa!\r"); pump(1)
try:
    p,st_=os.waitpid(pid,os.WNOHANG); print("EXIT",st_ if p else "still running")
except Exception as ex: print("EXIT?",ex)
