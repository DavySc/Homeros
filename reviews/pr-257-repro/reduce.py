import sys, os, json, re
from concurrent.futures import ThreadPoolExecutor
src = open('tools/conform.py').read()
src = src[:src.rindex('main()')]
g = {'__name__': 'conform', '__file__': 'tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
DRV = 'build/san/conform_drv'
def differs(c):
    w = g['nvim1']([dict(c, feed=g['mouse_feed'](c['keys']))])[0]
    if 'crashed' in w: return False
    o = g['ours'](DRV, c)
    return not g['same'](o, w), w, o
def d(c):
    r = differs(c)
    return r and r[0]
def minimize(c):
    keys = list(c['keys'])
    n = 2
    while len(keys) >= 2:
        chunk = max(1, len(keys) // n)
        done = False
        for i in range(0, len(keys), chunk):
            k2 = keys[:i] + keys[i + chunk:]
            if k2 and d(dict(c, keys=k2)):
                keys = k2; n = max(n - 1, 2); done = True; break
        if not done:
            if chunk == 1: break
            n = min(n * 2, len(keys))
    c = dict(c, keys=keys)
    # shrink text by lines
    lines = c['text'].split('\n')
    i = 0
    while i < len(lines) and len(lines) > 1:
        t = '\n'.join(lines[:i] + lines[i + 1:])
        if d(dict(c, text=t)): lines = lines[:i] + lines[i + 1:]
        else: i += 1
    c = dict(c, text='\n'.join(lines))
    r = differs(c)
    return {'text': c['text'], 'keys': c['keys'], 'nvim': r[1], 'ours': r[2]}
cases = []
for f in sys.argv[2:]:
    for l in open(f, encoding='utf-8', errors='surrogateescape'):
        m = re.match(r'DIFF text=(".*") keys=(\[.*\])$', l)
        if m: cases.append({'text': json.loads(m[1]), 'keys': json.loads(m[2]), 'mc': 1})
with ThreadPoolExecutor(4) as x: out = list(x.map(minimize, cases))
json.dump(out, open(sys.argv[1], 'w'), ensure_ascii=False, indent=1)
print(len(out))
