import os, json, re, sys
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()').replace('timeout=600', 'timeout=30')
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
def differs(c):
    try: w = g['nvim1']([dict(c, keys=g['nvim_keys'](c['keys']), feed=g['mouse_feed'](c['keys']))])[0]
    except Exception: return None
    o = g['ours'](sys.argv[2], c)
    return (w, o) if not g['same'](o, w) else None
for m in re.finditer(r'^DIFF text=(".*?") keys=(\[.*?\])\n', open(sys.argv[1], encoding='utf-8').read(), re.M):
    c = {'text': json.loads(m[1]), 'keys': json.loads(m[2])}
    if not differs(c): print('no longer differs'); continue
    ch = True
    while ch:
        ch = False
        for i in range(len(c['keys'])):
            t = dict(c, keys=c['keys'][:i] + c['keys'][i+1:])
            if differs(t): c = t; ch = True; break
    w, o = differs(c)
    print(json.dumps(c, ensure_ascii=False), '\n  nvim', w['lines'], w['cursor'], '\n  ours', o.get('lines'), o.get('cursor'))
