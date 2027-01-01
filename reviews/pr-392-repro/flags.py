# flags.py SEEDS N: cases a rule that gained "split" covers by keys and text; run; which differ and are known by no rule of the new list
import sys, json, random
sys.path.insert(0, '/tmp/rv/lane/tools')
import conform as c
new = json.load(open('/tmp/rv/lane/tests/conform-known.json')); old = json.load(open('/tmp/rv/known-c367.json'))
ch = [k for o, k in zip(old, new) if o.get('split') != k.get('split')]
print(len(ch), 'rules gained the flag')
cases = []
for seed in range(7001, 7001 + int(sys.argv[1])):
    n = int(sys.argv[2]); r = random.Random(seed)
    cases += [c.gen_case(r) for _ in range(n)]
    for i, (f, d) in enumerate([(c.gen_mouse, 5), (c.gen_macro, 5), (c.gen_code, 5), (c.gen_line, 10)], 1):
        rm = random.Random(seed * 7919 + i); cases += [f(rm) for _ in range(n // d)]
    rm = random.Random(seed * 7919 + 5); cases += [c.gen_case(rm, '.go') for _ in range(n // 10)]
    rm = random.Random(seed * 7919 + 6); cases += [c.gen_paste(rm) for _ in range(n // 5)]
qs = [q for q in cases if c.known_rule(ch, q, w={'split': 1})]
want = c.nvim(qs); got = [c.ours('/tmp/rv/ab/drv', q) for q in qs]
d = [(q, w, g) for q, w, g in zip(qs, want, got) if 'crashed' not in w and not c.same(g, w)]
bad = [(q, w, g) for q, w, g in d if not c.known_rule(new, q, w=w)]
print(len(cases), 'cases,', len(qs), 'covered by keys and text,', len(d), 'differ,', sum(c.split(w) for q, w, g in d), 'of them with a split,', len(bad), 'known by no rule now')
for q, w, g in bad[:6]: print('  ', json.dumps(q, ensure_ascii=False)[:500]); print('    nvim', ascii(w.get('lines'))[:200], w.get('cursor')); print('    ours', ascii(g.get('lines'))[:200], g.get('cursor'))
