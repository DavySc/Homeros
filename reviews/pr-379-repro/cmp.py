import sys, json
tree, f = sys.argv[1:3]; sys.path.insert(0, tree+'/tools'); sys.argv=['x']
import conform as c
drvs=['/home/claude/Homeros/build/san/conform_drv', '/home/claude/pl/build/san/conform_drv']
cs=json.load(open(f)); w=c.nvim(cs)
for q,a in zip(cs,w):
    m,p=[c.ours(d,q) for d in drvs]
    sm,sp=[ 'same' if c.same(g,a) else 'DIFF' for g in (m,p)]
    print(sm,sp,ascii(q['text']),ascii(''.join(q['keys'])), '' if sp=='same' else '\n    nvim %a %a\n    pr   %a %a'%(a['lines'],a['cursor'],p.get('lines'),p.get('cursor',p)))
