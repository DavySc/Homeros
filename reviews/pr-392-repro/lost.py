# lost.py SEEDS N: cases the earlier list (c367887c) excuses by a rule and the new list (4f336a81) by none, and the other way; run, and which differ
import sys, json, random
sys.path.insert(0, '/tmp/rv/lane/tools')
import conform as c
new = json.load(open('/tmp/rv/lane/tests/conform-known.json')); old = json.load(open('/tmp/rv/known-c367.json'))
cases = []
for seed in range(7001, 7001 + int(sys.argv[1])):
    n = int(sys.argv[2]); r = random.Random(seed)
    cases += [c.gen_case(r) for _ in range(n)]
    for i, (f, d) in enumerate([(c.gen_mouse, 5), (c.gen_macro, 5), (c.gen_code, 5), (c.gen_line, 10)], 1):
        rm = random.Random(seed * 7919 + i); cases += [f(rm) for _ in range(n // d)]
    rm = random.Random(seed * 7919 + 5); cases += [c.gen_case(rm, '.go') for _ in range(n // 10)]
    rm = random.Random(seed * 7919 + 6); cases += [c.gen_paste(rm) for _ in range(n // 5)]
S = {'split': 1}
# keys and text only (as if a split was written), so the flags do not count here
lost = [q for q in cases if c.known_rule(old, q, w=S) and not c.known_rule(new, q, w=S)]
gain = [q for q in cases if c.known_rule(new, q, w=S) and not c.known_rule(old, q, w=S)]
print(len(cases), 'cases; by keys and text:', len(lost), 'only the old list covers,', len(gain), 'only the new')
for name, qs in (('LOST', lost), ('GAINED', gain)):
    want = c.nvim(qs); got = [c.ours('/tmp/rv/ab/drv', q) for q in qs]
    d = [(q, w, g) for q, w, g in zip(qs, want, got) if 'crashed' not in w and not c.same(g, w)]
    print(name, len(qs), 'run,', len(d), 'differ')
    for q, w, g in d[:6]:
        print('  ', json.dumps(q['keys'], ensure_ascii=False)[:700]); print('     nvim', w.get('cursor'), w.get('view'), 'ours', g.get('cursor'), g.get('view'), 'old rule:', c.known_rule(old, q, w=w)['why'][:50] if c.known_rule(old, q, w=w) else None, '| new:', c.known_rule(new, q, w=w) and c.known_rule(new, q, w=w)['why'][:50])
