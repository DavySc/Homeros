# ab.py N SEED...: Neovim's answers with the old harness (b4394098) and the new (c2b31d06), case by case
import sys, json, random
sys.path.insert(0, '/tmp/rv/ab')
import conform_old as o, conform_new as c
n = int(sys.argv[1])
tot = nd = 0
for seed in map(int, sys.argv[2:]):
    r = random.Random(seed)
    cases = [c.gen_case(r) for _ in range(n)]
    for i, (f, d) in enumerate([(c.gen_mouse, 5), (c.gen_macro, 5), (c.gen_code, 5), (c.gen_line, 10)], 1):
        rm = random.Random(seed * 7919 + i); cases += [f(rm) for _ in range(n // d)]
    rm = random.Random(seed * 7919 + 5); cases += [c.gen_case(rm, '.go') for _ in range(n // 10)]
    rm = random.Random(seed * 7919 + 6); cases += [c.gen_paste(rm) for _ in range(n // 5)]
    a = o.nvim(cases); b = c.nvim(cases)
    d = [(q, x, y) for q, x, y in zip(cases, a, b) if x != y]
    tot += len(cases); nd += len(d)
    print('seed %d: %d cases, %d where the two harnesses get another answer from Neovim; old split %d new split %d; crashed %d/%d' % (seed, len(cases), len(d), sum('split' in x for x in a), sum('split' in x for x in b), sum('crashed' in x for x in a), sum('crashed' in x for x in b)), flush=True)
    for q, x, y in d[:10]:
        print('  ', json.dumps(q, ensure_ascii=False)[:600]); print('     old', ascii(x)[:400]); print('     new', ascii(y)[:400])
    json.dump([dict(q, old=x, new=y) for q, x, y in d], open('/tmp/rv/ab/diff-%d.json' % seed, 'w'), ensure_ascii=False)
print('total', tot, 'differ', nd)
