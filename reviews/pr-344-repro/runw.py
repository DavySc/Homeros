# run the cases only the new rules cover: how many really differ from Neovim?
import json, sys
sys.path.insert(0, '/home/claude/pr344/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
w = json.load(open('width.json'))
res = {}
for rule, cases in w.items():
    if not cases: continue
    want = C.nvim(cases)
    with ThreadPoolExecutor(3) as x: got = list(x.map(lambda c: C.ours('/home/claude/r344/drv-pr', c), cases))
    d = [(c, wn, g) for c, wn, g in zip(cases, want, got) if 'crashed' not in wn and not C.same(g, wn)]
    print('%3d of %3d differ: %s' % (len(d), len(cases), rule), flush=True)
    res[rule] = [{'case': c, 'nvim': wn, 'ours': {'lines': g.get('lines'), 'cursor': g.get('cursor'), 'error': g.get('error')}} for c, wn, g in d]
json.dump(res, open('width-diff.json', 'w'), ensure_ascii=False, indent=1)
