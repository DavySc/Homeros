import sys, os, json, re
src = open('conf.py').read()
src = src[:src.rindex('main()')]
exec(src)
DRV = os.environ.get('DRV', 'build/san/conform_drv')
def diff(cases):
    w = nvim(cases)
    with ThreadPoolExecutor(4) as x: g = list(x.map(lambda c: ours(DRV, c), cases))
    return [(not same(gg, ww)) and 'crashed' not in ww for gg, ww in zip(g, w)], w, g
def toks(keys): return [t for k in keys for t in re.findall('<[^<>]+>|.', k)]
def reduce(c):
    keys = toks(c['keys'])
    while True:
        cand = [dict(c, keys=keys[:i] + keys[i+1:]) for i in range(len(keys))]
        d, _, _ = diff(cand)
        hit = [i for i, x in enumerate(d) if x]
        if not hit: break
        keys = cand[hit[-1]]['keys']
    return dict(c, keys=keys)
def parse(path):
    out = []
    for l in open(path):
        m = re.match(r'DIFF text=(".*") keys=(\[.*\])$', l.rstrip('\n'))
        if m: out.append({'text': json.loads(m[1]), 'keys': json.loads(m[2]), 'mc': 1})
    return out
