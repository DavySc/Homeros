# red2.py FILE.jsonl: shrink each "DIFF/base same" case while the PR differs from Neovim and the base does not
import sys, json, re
sys.path.insert(0, '/tmp/l4/tools')
import conform as C
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
PR, BASE = '/tmp/l4/build/san/conform_drv', '/tmp/lb/build/san/conform_drv'
def fix(c): return dict(c, keys=[t for k in c['keys'] for t in (re.findall('<[^<>]+>|.', k, re.S) if k.startswith(':') else [k])])
def diff(c):
    try: w = C.nvim([c])[0]
    except Exception: return False
    if not w or 'lines' not in w: return False
    return not C.same(C.ours(PR, c), w) and C.same(C.ours(BASE, c), w) and w
for l in open(sys.argv[1]):
    d = json.loads(l)
    if 'DIFF/base same' not in d['tag']: continue
    c = fix(d['c'])
    if not diff(c): print('# no longer', ''.join(c['keys'])); continue
    ch = True
    while ch:
        ch = False
        for size in (8, 4, 2, 1):
            i = 0
            while i < len(c['keys']):
                t = dict(c, keys=c['keys'][:i] + c['keys'][i + size:])
                if t['keys'] and diff(t): c = t; ch = True
                else: i += 1
        ls = c['text'].split('\n')
        i = 0
        while i < len(ls):
            t = dict(c, text='\n'.join(ls[:i] + ls[i + 1:]))
            if diff(t): c = t; ls = c['text'].split('\n'); ch = True
            else: i += 1
    w = diff(c)
    print(json.dumps(c, ensure_ascii=False), '\n  nvim', w['lines'], w['cursor'], '\n  PR  ', [C.ours(PR, c).get(k) for k in ('lines', 'cursor')], '\n  base', [C.ours(BASE, c).get(k) for k in ('lines', 'cursor')])
