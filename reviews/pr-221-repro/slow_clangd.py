import sys,os,tempfile,shutil,statistics as s
sys.path.insert(0,"/home/claude/Homeros/tools"); import bench
base=os.environ["PATH"]; res={}
for i in range(5):
    for name,pre in (("plain",""),("clangd+0.3s","/tmp/rv/slow03:"),("clangd+0.8s","/tmp/rv/slow08:")):
        os.environ["PATH"]=pre+base
        d=tempfile.mkdtemp(prefix="bench-",dir="/var/tmp")
        r=bench.t_clangd(["/tmp/rv/homeros-clean","-t"],d,warm=0); shutil.rmtree(d)
        res.setdefault(name,[]).append(r); print(name,r,flush=True)
for n,v in res.items():
    for k in ("cold_gd_ms","start_to_gd_ms"):
        x=sorted(a[k] for a in v); print(n,k,"median %.1f (%.1f-%.1f)"%(s.median(x),x[0],x[-1]))
