# reduce.py FILE.jsonl [TAGSUB]: shrink each case (keys, then text lines) while the PR's driver still differs from Neovim; prints the reduced case and what the base does
import sys, json
sys.path.insert(0, '/tmp/l4/tools')
import conform as C
for ch in 'abcdefghijklmnopqrstuvwxyz': C.CODES.setdefault('<C-%s>' % ch, ord(ch) - 96)
PR, BASE = '/tmp/l4/build/san/conform_drv', '/tmp/lb/build/san/conform_drv'
import re
MUST = sys.argv[3] if len(sys.argv) > 3 else ''
NOT = sys.argv[4] if len(sys.argv) > 4 else ''
def diff(c, drv=PR):
    ks = ''.join(c['keys'])
    if not re.search(MUST, ks) or (NOT and re.search(NOT, ks)): return False
    try: w = C.nvim([c])[0]
    except Exception: return False
    if not w or 'lines' not in w: return False
    g = C.ours(drv, c)
    return not C.same(g, w) and (w, g)
seen = set()
for l in open(sys.argv[1]):
    d = json.loads(l); c = d['c']
    if len(sys.argv) > 2 and sys.argv[2] not in d['tag']: continue
    if not diff(c): print('# no longer differs', ''.join(c['keys'])); continue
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
        while i < len(ls) and len(ls) > 1:
            t = dict(c, text='\n'.join(ls[:i] + ls[i + 1:]))
            if diff(t): c = t; ls = c['text'].split('\n'); ch = True
            else: i += 1
        # shorten long lines by words
        ls = c['text'].split('\n')
        for j in range(len(ls)):
            ws = ls[j].split(' ')
            i = 0
            while i < len(ws) and len(ws) > 1:
                t = dict(c, text='\n'.join(ls[:j] + [' '.join(ws[:i] + ws[i + 1:])] + ls[j + 1:]))
                if len(ws) > 6 and diff(t): c = t; ws = ws[:i] + ws[i + 1:]; ls[j] = ' '.join(ws); ch = True
                else: i += 1
    key = ''.join(c['keys'])[-12:]
    w, g = diff(c)
    b = C.ours(BASE, c)
    print(json.dumps(c, ensure_ascii=False))
    print('   nvim', ascii(w['lines'])[:300], w['cursor'], 'split' if C.split(w) else '')
    print('   ours', ascii(g.get('lines'))[:300], g.get('cursor') or g)
    print('   base', 'same as nvim' if C.same(b, w) else 'same as PR' if (b.get('lines'), b.get('cursor')) == (g.get('lines'), g.get('cursor')) else 'third: %s %s' % (ascii(b.get('lines'))[:200], b.get('cursor')))
    sys.stdout.flush()
