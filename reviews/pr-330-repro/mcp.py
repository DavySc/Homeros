# mcp.py SEED N DRIVER FAMILY: pastes with multiple cursors against Neovim 0.13 ($NVIM).
# FAMILY a: Insert-mode pastes; a case that differs is run again with the paste typed (twin).
# FAMILY b: Normal and Visual mode pastes among motions, cursor keys and x.
import os, json, random, sys, collections
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()').replace('timeout=600', 'timeout=60')
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
r = random.Random(int(sys.argv[1])); fam = sys.argv[4]; cases = []
def P(t): return '<PasteStart>' + t + '<PasteEnd>'
def text(): return ''.join(r.choice(['X', 'Y', 'é', ' ', 'ab', '\n', '(', '𝓝']) for _ in range(r.randint(0, 5)))
def typed(t): return ['<CR>' if c == '\n' else c for c in t]
for _ in range(int(sys.argv[2])):
    keys = []; twin = []
    def add(k, t=None): keys.extend(k); twin.extend(k if t is None else t)
    for _ in range(r.randint(1, 3)):
        m = []; g['motion'](r, m, False); add(m); add([r.choice(g['MC'])])
    for _ in range(r.randint(1, 4)):
        x = r.random()
        if x < .25: m = []; g['motion'](r, m, False); add(m)
        elif x < .4: add([r.choice(g['MC'])])
        elif fam == 'a':
            add([r.choice(['i', 'a', 'A', 'I', 'o', 'O', 'R', 'cw', 'S'])])
            for _ in range(r.randint(1, 3)):
                if r.random() < .6: t = text(); add([P(t)], typed(t))
                else: add([r.choice(['q', 'Z', ' ', '<BS>', '<CR>'])])
            add(['<Esc>'])
            if r.random() < .3: add([r.choice(['u', '.', 'u', '<C-r>'])])
        else:
            y = r.random()
            if y < .6: add([P(text())])
            elif y < .75: add([r.choice(['v', 'V']), P(text())])
            else: add([r.choice(['x', 'u', '<C-r>', '.', 'dd', 'J'])])
    c = {'text': g['gen_text'](r), 'keys': keys, 'mc': 1}; c['twin'] = twin
    cases.append(c)
want = g['nvim']([{k: v for k, v in c.items() if k != 'twin'} for c in cases])
D = [c for c, w in zip(cases, want) if not g['same'](g['ours'](sys.argv[3], c), w)]
W = {id(c): w for c, w in zip(cases, want)}
tw = 0
if fam == 'a' and D:
    tc = [{'text': c['text'], 'keys': c['twin'], 'mc': 1} for c in D]
    tww = g['nvim'](tc)
    for c, t, w in zip(D, tc, tww): c['twindiff'] = not g['same'](g['ours'](sys.argv[3], t), w); tw += c['twindiff']
for c in D:
    w = W[id(c)]; o = g['ours'](sys.argv[3], c)
    print('DIFF%s text=%s keys=%s\n  nvim %r %r mc %r\n  ours %r %r mc %r' % (' (typed twin differs too)' if c.get('twindiff') else '', json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False), w['lines'], w['cursor'], w.get('mc'), o.get('lines'), o.get('cursor') or o, o.get('mc')))
print(len(cases), 'cases family', fam, ':', len(D), 'differ;', tw, 'of them also with the paste typed')
