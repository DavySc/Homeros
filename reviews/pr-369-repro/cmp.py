import subprocess,sys,re
from concurrent.futures import ThreadPoolExecutor
M={'<C-c>':'\\x03','<Esc>':'\\x1b','<C-o>':'\\x0f','<C-v>':'\\x16','<CR>':'\\r','<C-n>':'\\x0e','<BS>':'\\x7f','<C-r>':'\\x12','<C-w>':'\\x17','<C-u>':'\\x15','<Left>':'\\x1b[D','<C-l>':'\\x0c','<C-a>':'\\x01'}
def raw(s): return re.sub(r'<[^>]+>',lambda m:M[m.group(0)],s)
T='ab cd\\nab cd\\nab cd\\n'
cases=[l.rstrip('\n') for l in open(sys.argv[1]) if l.strip() and l[0]!='#']
def run(c):
    st=c.split(' | ')
    o=lambda a: subprocess.run(a,capture_output=True,text=True).stdout.strip()
    return c,o(['python3','hf.py','/tmp/rv/h-pr',T]+st),o(['python3','hf.py','/tmp/rv/h-main',T]+st),o(['python3','nv.py',T]+[raw(s) for s in st])
with ThreadPoolExecutor(4) as ex:
    for c,p,m,n in ex.map(run,cases):
        print(('SAME ' if p==n else 'DIFF ')+('(main differs) ' if m!=p else '')+c); 
        if p!=n or m!=p: print('   pr  ',p,'\n   main',m,'\n   nvim',n)
