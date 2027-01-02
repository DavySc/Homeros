#!/usr/bin/python3 -I
# relay between the editor and a language server, logging each message and its time (review of PR 391)
import subprocess,sys,os,threading,time,json,queue
me=os.path.basename(sys.argv[0]); mydir=os.path.dirname(os.path.abspath(sys.argv[0]))
real=next(os.path.join(d,me) for d in os.environ["PATH"].split(":") if d and os.path.abspath(d)!=mydir and os.access(os.path.join(d,me),os.X_OK))
p=subprocess.Popen([real]+sys.argv[1:],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=open(os.environ["LOG"]+".err","wb"))
log=open(os.environ["LOG"],"a",buffering=1)
D=float(os.environ.get("DELAY","0"))/1000
Q=queue.Queue()
def late():
    while True:
        t,b=Q.get(); time.sleep(max(0,t-time.time()))
        while b: b=b[os.write(1,b):]
threading.Thread(target=late,daemon=True).start()
def pump(r,w,d):
    buf=b""
    while True:
        b=os.read(r,1<<20)
        if not b: break
        t=time.time(); b0=b
        if d=="<" and D: Q.put((t+D,b))
        else:
            while b: b=b[os.write(w,b):]
        buf+=b0
        while True:
            k=buf.find(b"\r\n\r\n")
            if k<0: break
            n=int(buf[:k].split(b"Content-Length:")[1].split(b"\r\n")[0])
            if len(buf)<k+4+n: break
            m=json.loads(buf[k+4:k+4+n]); buf=buf[k+4+n:]
            r_=m.get("result"); it=r_.get("items") if isinstance(r_,dict) else r_ if isinstance(r_,list) else None
            log.write(json.dumps([round(t,3),d,m.get("id"),m.get("method"),(len(it),r_.get("isIncomplete") if isinstance(r_,dict) else None) if it is not None and m.get("method") is None else None,m.get("error"),m.get("params") if m.get("method") in("$/cancelRequest",) else None])+"\n")
    try: os.close(w)
    except OSError: pass
threading.Thread(target=pump,args=(0,p.stdin.fileno(),">"),daemon=True).start()
pump(p.stdout.fileno(),1,"<")
