import subprocess,sys,time
N=int(sys.argv[2]); T='ab\\n'*N
st=['<C-n>'*50]*((N-1)//50)+sys.argv[3:]
t=time.time()
o=subprocess.run(['python3','hf.py',sys.argv[1],T]+st,capture_output=True,text=True).stdout
import ast
try:
    s=ast.literal_eval(o.strip().split('\n')[-1]); L=s.split('\n')[:-1]
    print(sys.argv[1],sys.argv[3:],'lines',len(L),'with x',sum(l=='abx' for l in L),'other',sorted(set(L)-{'ab','abx'})[:5],'%.1fs'%(time.time()-t))
except Exception as e: print(o[-800:])
