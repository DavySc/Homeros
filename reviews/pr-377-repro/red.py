# red.py FILE: each "DIFF text=... keys=[...]" line of a conform.py run, shrunk while it still differs from Neovim 0.13
import sys, re, json, os
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ.setdefault('NVIM', '/tmp/n13/nvim-linux-x86_64/bin/nvim')
import conform as C
drv = '/tmp/rv/drv'
def differs(text, keys):
    c = {'text': text, 'keys': keys, 'mc': 1}
    try: w = C.nvim([c])[0]
    except Exception: return False
    g = C.ours(drv, c)
    if 'crashed' in w: return False
    return not C.same(g, w), w, g
def shrink(text, keys):
    n = len(keys)
    size = max(1, n // 2)
    while size >= 1:
        i = 0
        while i < len(keys):
            k2 = keys[:i] + keys[i + size:]
            r = differs(text, k2)
            if r and r[0] and (not os.environ.get("KEEP") or os.environ["KEEP"] in k2): keys = k2
            else: i += size
        size //= 2
    return keys
want = set(sys.argv[2:])
n = 0
for l in open(sys.argv[1]):
    m = re.match(r'DIFF text=(".*?") keys=(\[.*\])', l)
    if not m: continue
    n += 1
    if want and str(n) not in want: continue
    text, keys = json.loads(m[1]), json.loads(m[2])
    keys = shrink(text, keys)
    lines = text.split('\n')
    # fewer lines of text too
    i = 0
    while i < len(lines):
        t2 = '\n'.join(lines[:i] + lines[i + 1:])
        r = differs(t2, keys)
        if r and r[0]: lines = lines[:i] + lines[i + 1:]
        else: i += 1
    text = '\n'.join(lines)
    _, w, g = differs(text, keys)
    print('%d: %s | %s\n   nvim %s %s %s\n   ours %s %s %s' % (n, json.dumps(text, ensure_ascii=False), ''.join(keys), w.get('lines'), w.get('cursor'), w.get('mc'), g.get('lines'), g.get('cursor'), g.get('mc')), flush=True)
