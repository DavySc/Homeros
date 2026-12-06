# pty echo round trip through raw cat: blocking select vs spinning reader, paced or not
import os,pty,select,time,statistics as s,sys,fcntl
def run(spin,gap,n=300):
    pid,fd=pty.fork()
    if pid==0: os.execvp("sh",["sh","-c","stty raw -echo; exec cat"])
    time.sleep(0.5)
    if spin: fcntl.fcntl(fd,fcntl.F_SETFL,os.O_NONBLOCK)
    lat=[]
    for i in range(n):
        t=time.monotonic(); os.write(fd,b"x")
        if spin:
            while True:
                try: os.read(fd,100); break
                except BlockingIOError: pass
        else:
            select.select([fd],[],[],1); os.read(fd,100)
        lat.append((time.monotonic()-t)*1000)
        if gap:
            if spin=="all":
                e=time.monotonic()+gap
                while time.monotonic()<e: pass
            else: time.sleep(gap)
    os.kill(pid,9); os.waitpid(pid,0); os.close(fd)
    lat.sort(); return "p50 %.3f p99 %.3f"%(s.median(lat),lat[int(.99*len(lat))])
for spin,gap in ((0,0.025),(1,0.025),("all",0.025),(0,0),(1,0)):
    print("spin=%s gap=%s"%(spin,gap),[run(spin,gap) for _ in range(3)])
