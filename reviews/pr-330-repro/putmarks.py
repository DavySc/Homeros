# putmarks.py SEED N DRIVER [OLD]: marks set, then a put or a paste of text with line breaks, then a jump to a mark and r#
import os, json, random, sys, collections
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()').replace('timeout=600', 'timeout=60').replace("g['mc'].sort()", "g.setdefault('mc', []).sort()")
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
r = random.Random(int(sys.argv[1])); cases = []
TEXT = 'abc def\nghi jkl\nmno pqr\nstu vwx\nyz'
def go(keys):
    keys += [r.choice(['gg', '2G', '3G', '4G', 'G'])] + r.choice([['0'], ['l'], ['w'], ['$'], ['2l'], ['w', 'l']])
for _ in range(int(sys.argv[2])):
    keys = []
    go(keys); keys += ['m', 'a']
    go(keys); keys += ['m', 'b']
    if r.random() < .6: go(keys); keys += [r.choice(['v', 'V', '<C-v>'])] + r.choice([[], ['l'], ['j'], ['e'], ['j', 'l']]) + ['<Esc>']
    T = r.choice(['X', 'X\n', 'X\nY', '\nY', 'X\nY\n', '\n', 'X\n\nY', 'XX\nYY\nZZ'])
    go(keys)
    x = r.random()
    if x < .3:   # a charwise register with those lines, put
        reg = ['O'] + [c if c != '\n' else '<CR>' for c in T] + ['<Esc>', 'gg', 'v'] + (['j'] * T.count('\n')) + ['$', 'h'] * (not T.endswith('\n')) + ['$'] * T.endswith('\n') + ['"', 'q', 'd']
        keys = reg + keys + ['"', 'q', r.choice(['p', 'P', 'gp', 'gP'])]
    else:
        P = '<PasteStart>' + T + '<PasteEnd>'
        keys += r.choice([[P], [P], ['i', P, '<Esc>'], ['a', P, '<Esc>'], ['R', P, '<Esc>'], ['v', P], ['v', 'l', P], ['V', P], ['A', P, '<Esc>']])
    keys += r.choice([['`', 'a', 'r', '#'], ['`', 'b', 'r', '#'], ["'", 'a', 'r', '#'], ['g', 'v', 'r', '#'], ['`', '<', 'r', '#'], ['`', '>', 'r', '#'], ['`', '[', 'r', '#'], ['`', ']', 'r', '#'], ['`', 'a', 'r', '#', '`', 'b', 'r', '%'], ['u', '`', 'a', 'r', '#'], ['u', '<C-r>', '`', 'a', 'r', '#'], ['u', '<C-r>', 'g', 'v', 'r', '#'], ['u', 'g', 'v', 'r', '#'], ['`', '`', 'r', '#']])
    cases.append({'text': TEXT, 'keys': keys})
want = g['nvim'](cases)
bad = 0; tails = collections.Counter(); oldbad = 0
for c, w in zip(cases, want):
    o = g['ours'](sys.argv[3], c)
    if g['same'](o, w): continue
    bad += 1
    old = ''
    if len(sys.argv) > 4:
        o2 = g['ours'](sys.argv[4], c); old = 'old same' if g['same'](o2, w) else 'old DIFF'; oldbad += old == 'old DIFF'
    tails[' '.join(c['keys'][-4:])] += 1
    print('DIFF %s keys=%s\n  nvim %r %r\n  ours %r %r' % (old, json.dumps(c['keys']), w['lines'], w['cursor'], o.get('lines'), o.get('cursor') or o))
print(len(cases), 'cases:', bad, 'differ;', oldbad, 'of them differ on the old driver too;', dict(tails))
