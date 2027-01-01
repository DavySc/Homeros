import sys, json
sys.path.insert(0, '/tmp/rv/ab')
import conform_new as c
cases = json.load(open(sys.argv[1]))
want = [q.pop('nvim') for q in cases]
got = c.nvim(cases)
d = [(q, w, g) for q, w, g in zip(cases, want, got) if any(g.get(k) != v for k, v in w.items())]
print(sys.argv[1], len(cases), 'recorded cases,', len(d), 'where Neovim under the new harness answers otherwise;', sum('split' in g for g in got), 'split')
for q, w, g in d[:8]: print('  ', json.dumps(q, ensure_ascii=False)[:400]); print('    rec', ascii(w)[:300]); print('    new', ascii(g)[:300])
