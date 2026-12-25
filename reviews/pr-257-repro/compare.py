import sys, json, re
src = open('tools/conform.py').read()
src = src[:src.rindex('main()')]
g = {'__name__': 'conform', '__file__': 'tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
DRV = 'build/san/conform_drv'
def run(text, keys):
    ks = re.findall(r'<[^<>]+>|.', keys)
    c = {'text': text, 'keys': ks, 'mc': 1}
    w = g['nvim1']([dict(c, feed=g['mouse_feed'](ks))])[0]
    o = g['ours'](DRV, c)
    ok = 'crashed' not in w and g['same'](o, w)
    print('SAME' if ok else 'DIFF', json.dumps(text, ensure_ascii=False), keys)
    if not ok:
        print('   nvim', w.get('lines'), w.get('cursor'), w.get('mc'), w.get('crashed', ''))
        print('   ours', o.get('lines'), o.get('cursor'), o.get('mc'), o.get('error', ''), o.get('stderr', '')[-1500:])
    else: print('       ', o.get('lines'), o.get('cursor'), o.get('mc'))
for l in sys.stdin:
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    t, k = l.split(' || ')
    run(json.loads(t), k)
