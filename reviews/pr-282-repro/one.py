import sys, json, os
src = open('tools/conform.py').read().replace('\nmain()', '\n')
C = type(sys)('C'); C.__dict__['__file__'] = os.path.abspath('tools/conform.py'); exec(compile(src, 'conform', 'exec'), C.__dict__)
drv = sys.argv[1]; cs = [json.loads(l) for l in sys.stdin if l.strip()]
for c, w in zip(cs, C.nvim(cs)):
    g = C.ours(drv, c)
    print('SAME' if C.same(g, w) else 'DIFF', json.dumps(c['keys'], ensure_ascii=False), '| nvim', w['cursor'], w.get('view'), w.get('mode'), '| ours', g.get('cursor'), g.get('view'), g.get('mode'))
