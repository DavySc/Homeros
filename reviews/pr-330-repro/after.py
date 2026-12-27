import os, json, random, sys
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()')
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
r = random.Random(int(sys.argv[1])); cases = []
for _ in range(int(sys.argv[2])):
    keys = []
    for _ in range(r.randint(0, 3)): g['motion'](r, keys)
    keys += r.choice([[], ['v'], ['V'], ['<C-v>'], ['i'], ['A'], ['R'], ['"', 'a'], ['"', 'a', 'y', 'y'], ['3']])
    if keys and keys[-1] in ('v', 'V', '<C-v>'):
        for _ in range(r.randint(0, 2)): g['motion'](r, keys)
    keys.append(g['paste'](r))
    if 'i' in keys[-2:] or 'A' in keys[-2:] or 'R' in keys[-2:]: keys.append('<Esc>')
    keys += r.choice([['j'], ['k'], ['j', 'x'], ['k', 'i', 'Z', '<Esc>'], ['p'], ['"', 'a', 'p'], ['P'], ['x', 'p'], ['d', 'd', 'j', 'p'], ['y', 'y', 'k', 'P'], ['<C-v>', 'j', 'I', 'Q', '<Esc>'], ['j', '.'], ['g', 'v', 'y', 'P'], ['`', '['], ['`', ']', 'x'], ["'", '[', 'd', "'", ']'], ['g', 'i', 'Z', '<Esc>'], ['`', '^', 'x'], ['`', '.', 'x'], ['u', 'j'], ['u', '<C-r>', 'k', 'x'], ['J'], ['$', 'j', 'x']])
    cases.append({'text': g['gen_text'](r), 'keys': ['gg' if k == 'go' else k for k in keys]})
want = g['nvim'](cases)
known = json.load(open('tests/conform-known.json')); bad = kn = 0
import collections; tails = collections.Counter()
for c, w in zip(cases, want):
    o = g['ours'](sys.argv[3], c)
    if g['same'](o, w): continue
    if 'error' not in o and g['known_rule'](known, c): kn += 1; continue
    bad += 1
    i = max(j for j, k in enumerate(c['keys']) if k.startswith('<Paste'))
    tails[' '.join(c['keys'][i + 1:])] += 1
    if bad <= int(sys.argv[4]): print('DIFF text=%s keys=%s\n  nvim %r %r\n  ours %r %r' % (json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), w['lines'], w['cursor'], o.get('lines'), o.get('cursor') or o))
print(len(cases), 'cases:', bad, 'differ,', kn, 'known;', dict(tails))
