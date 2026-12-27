# twin.py SEED N DRIVER: Insert-mode pastes with cursors (no line break in the text) against the same text typed, both on our driver
import os, json, random, sys
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()')
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
from concurrent.futures import ThreadPoolExecutor
r = random.Random(int(sys.argv[1])); cases = []
def P(t): return '<PasteStart>' + t + '<PasteEnd>'
def text(): return ''.join(r.choice(['X', 'Y', 'é', ' ', 'ab', '𝓝', '0', '-']) for _ in range(r.randint(0, 5)))
for _ in range(int(sys.argv[2])):
    keys = []; twin = []
    def add(k, t=None): keys.extend(k); twin.extend(k if t is None else t)
    for _ in range(r.randint(1, 3)):
        m = []; g['motion'](r, m, False); add(m); add([r.choice(g['MC'])])
    for _ in range(r.randint(1, 4)):
        x = r.random()
        if x < .2: m = []; g['motion'](r, m, False); add(m)
        elif x < .3: add([r.choice(g['MC'])])
        elif x < .4: add([r.choice(['x', 'u', '<C-r>', '.', 'dd', 'J', 'Q'])])
        else:
            add([r.choice(['i', 'a', 'A', 'I', '3i', '2A', 'cw', 'C', 's'])])
            for _ in range(r.randint(1, 3)):
                if r.random() < .6: t = text(); add([P(t)], list(t))
                else: add([r.choice(['q', 'Z', ' ', '<Left>'*0 or 'W'])])
            add(['<Esc>'])
    cases.append(({'text': g['gen_text'](r), 'keys': keys, 'mc': 1}, {'text': None, 'keys': twin, 'mc': 1}))
for a, b in cases: b['text'] = a['text']
def run(c): return g['ours'](sys.argv[3], c)
with ThreadPoolExecutor(4) as x:
    A = list(x.map(run, [a for a, b in cases])); B = list(x.map(run, [b for a, b in cases]))
bad = err = 0
for (a, b), oa, ob in zip(cases, A, B):
    if 'error' in oa: err += 1; print('ERROR', json.dumps(a, ensure_ascii=False), str(oa)[:1500]); continue
    if oa == ob: continue
    bad += 1
    print('DIFF text=%s keys=%s\n  pasted %r %r mc %r\n  typed  %r %r mc %r' % (json.dumps(a['text'], ensure_ascii=False), json.dumps(a['keys'], ensure_ascii=False), oa.get('lines'), oa.get('cursor'), oa.get('mc'), ob.get('lines'), ob.get('cursor'), ob.get('mc')))
print(len(cases), 'cases:', bad, 'differ between pasted and typed,', err, 'errors')
