import subprocess,sys
from concurrent.futures import ThreadPoolExecutor
o,n,l=sys.argv[1:4]
def r(e,f): 
    x=subprocess.run([e,"-t",f],capture_output=True); return x.returncode,x.stdout,x.stderr
def one(f): return f,r(o,f),r(n,f)
d=[(f,a[0],b[0]) for f,a,b in ThreadPoolExecutor(4).map(one,[x.strip() for x in open(l)]) if a!=b]
print(len(d),"differ under -t"); [print(" ",*x) for x in d[:15]]
