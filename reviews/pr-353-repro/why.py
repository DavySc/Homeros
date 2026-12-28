import sys, json, os, collections
src = open('/home/claude/w353/tools/conform.py').read().rsplit('\nmain()', 1)[0]
src = src.replace("'<C-p>': 16,", "'<C-p>': 16, '<C-c>': 3, '<C-q>': 17, '<C-j>': 10, '<C-m>': 13, '<C-n>': 14,")
g = {'__name__': 'conform', '__file__': '/home/claude/w353/tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
known = json.load(open('/home/claude/w353/tests/conform-known.json'))
cases = json.load(open(sys.argv[1]))
want = g['nvim'](cases)
cl = collections.Counter(); out = []
for c, w in zip(cases, want):
    p = g['ours']('/home/claude/w353/build/san/conform_drv', c)
    if g['same'](p, w): continue
    b = g['ours']('/home/claude/wbase/build/san/conform_drv', c)
    k = g['known_rule'](known, c)
    why = (k['why'][:70] if isinstance(k, dict) else str(k)[:70]) if k else 'UNKNOWN'
    cl[(why, 'base same as PR' if g['same'](b, p) else 'base other')] += 1
    out.append({'case': c, 'nvim': w, 'pr': p, 'base_equals_pr': g['same'](b, p), 'why': why})
for k, v in cl.most_common(): print(v, k)
json.dump(out, open(sys.argv[2], 'w'), ensure_ascii=False, indent=0)
