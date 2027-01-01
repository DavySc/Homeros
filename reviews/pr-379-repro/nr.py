import sys,json,random
from concurrent.futures import ThreadPoolExecutor
T='/home/claude/pl'; sys.path.insert(0,T+'/tools'); import conform as c
new=json.load(open(T+'/tests/conform-known.json')); old=json.load(open('/home/claude/Homeros/tests/conform-known.json'))
ok={json.dumps(k,sort_keys=True) for k in old}; add=[k for k in new if json.dumps(k,sort_keys=True) not in ok]
cases=[]
for seed in range(int(sys.argv[1]),int(sys.argv[2])):
    r=random.Random(seed); n=8000; cases+=[c.gen_case(r) for _ in range(n)]
    for i,(f,d) in enumerate([(c.gen_mouse,5),(c.gen_macro,5),(c.gen_code,5),(c.gen_line,10)],1):
        rm=random.Random(seed*7919+i); cases+=[f(rm) for _ in range(n//d)]
print(len(cases))
S={'lines':['\udc80']}; out=[]
for k in add:
    cov=[q for q in cases if c.known_rule([k],q,w=S)]; tot=len(cov); cov=cov[:120]
    W=c.nvim(cov)
    with ThreadPoolExecutor(3) as x: G=list(x.map(lambda q:c.ours(T+'/build/san/conform_drv',q),cov))
    d=[(q,w,g) for q,w,g in zip(cov,W,G) if 'crashed' not in w and not c.same(g,w) and c.known_rule([k],q,w=w)]
    al=[t for t in d if not c.known_rule([z for z in new if z is not k],t[0],w=t[1])]
    print('\nRULE',k['why'][:70],'| covers',tot,'ran',len(cov),'differ',len(d),'alone',len(al),flush=True)
    for q,w,g in al[:6]: print('  ',ascii(q['text'])[:150],ascii(''.join(q['keys']))[:200],'\n     nv',ascii(w['lines'])[:160],w['cursor'],'\n     us',ascii(g.get('lines'))[:160],g.get('cursor'))
