import sys, json, collections
src = open('/home/claude/w353/tools/conform.py').read().rsplit('\nmain()', 1)[0]
src = src.replace("'<C-p>': 16,", "'<C-p>': 16, '<C-c>': 3, '<C-q>': 17, '<C-j>': 10, '<C-m>': 13, '<C-n>': 14,")
g = {'__name__': 'conform', '__file__': '/home/claude/w353/tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
tot = 0; out = []
for f in sys.argv[2:]:
    cases = json.load(open(f)); want = g['nvim'](cases); tot += len(cases)
    for c, w in zip(cases, want):
        p = g['ours'](sys.argv[1], c)
        if not g['same'](p, w): out.append({'case': c, 'nvim': w, 'ours': p})
nul = [x for x in out if '\\u0000' in json.dumps(x['nvim'].get('lines'))]
print('%d cases, %d differ, %d of them where Neovim writes a NUL' % (tot, len(out), len(nul)))
for x in out:
    if x not in nul: print(json.dumps(x['case'], ensure_ascii=False), '\n  nvim', x['nvim'].get('lines'), x['nvim'].get('cursor'), '\n  ours', x['ours'].get('lines'), x['ours'].get('cursor') or x['ours'])
