import sys,json
T=sys.argv[1]; sys.path.insert(0,T+'/tools'); import conform as c
t='package a\n\nfunc f() {\n\tx := 1\n}\n\nfunc g() {\n}\n\nfunc h() {\n}\n'
ks=[['3',']]'],['d',']]'],['d','3',']]'],['2','d',']]'],['"','a','d',']]','G','"','a','p'],['v',']]','d'],['3',']]','[['],['h',']]'],['3','h',']]'],['c',']]','x','<Esc>'],['i',']]','<Esc>'],['f',']]'],['g',']]'],['r',']]'],['3','"','a','y',']]','P'],['q','a',']]','q','@','a'],['d',']]','.'],['g','U','2','[]','.'],['y',']]','P']]
cs=[{'text':t,'keys':k,'ext':'.go'} for k in ks]
for q,w in zip(cs,c.nvim(cs)):
    g=c.ours(T+'/build/san/conform_drv',q); print('same' if c.same(g,w) else 'DIFF',''.join(q['keys']), w['cursor'],len(w['lines']))
