# hf.py BIN TEXT STEP [STEP...]: the steps typed one write each into the editor through tests' flow driver; prints the file
import sys,subprocess,os,tempfile
bin_,text=sys.argv[1],sys.argv[2].encode().decode('unicode_escape')
d=tempfile.mkdtemp(dir='/tmp/rv/w'); out=d+'/out.txt'; fl=d+'/f.txt'; src=d+'/src.txt'
open(src,'w').write(text)
L=['# requirements (design/FEATURES.md): F3.7','$ cp %s c.c'%src,'start c.c','see '+text.split('\n')[0][:20]]
sl='0.4'
for s in sys.argv[3:]:
    if s[0]=='@': sl=s[1:]; continue
    L.append('keys '+s); L.append('$ sleep '+sl)
L+=['keys <Esc>:w!<CR>','see written','$ cat c.c > '+out,'keys :q!<CR>','end']
open(fl,'w').write('\n'.join(L)+'\n')
r=subprocess.run(['/home/claude/Homeros/build/san/flow',bin_,fl],capture_output=True,text=True,cwd='/home/claude/Homeros',env=dict(os.environ,PATH='/usr/bin:/bin'))
if r.returncode: print('FLOW FAIL',r.stderr[-1500:])
print(repr(open(out).read()) if os.path.exists(out) else 'no file')
