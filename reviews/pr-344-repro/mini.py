# mini.py: shrink a case (JSON on stdin) keeping "PR differs from Neovim, base does not"
import json, sys
sys.path.insert(0, '/home/claude/pr344/tools')
import conform as C
c = json.load(sys.stdin)
mode = sys.argv[1] if len(sys.argv) > 1 else 'broken'
def bad(c):
    w = C.nvim([c])[0]
    if 'crashed' in w: return False
    p = C.same(C.ours('/home/claude/r344/drv-pr', c), w); b = C.same(C.ours('/home/claude/r344/drv-base', c), w)
    return (not p and b) if mode == 'broken' else (not p)
assert bad(c)
ch = True
while ch:
    ch = False
    i = 0
    while i < len(c['keys']):
        t = dict(c, keys=c['keys'][:i] + c['keys'][i+1:])
        if bad(t): c, ch = t, True
        else: i += 1
    i = 0
    while i < len(c['text']):
        t = dict(c, text=c['text'][:i] + c['text'][i+1:])
        if bad(t): c, ch = t, True
        else: i += 1
print(json.dumps(c, ensure_ascii=False))
