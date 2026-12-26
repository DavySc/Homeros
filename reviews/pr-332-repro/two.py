import sys, json
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
k = json.loads(sys.argv[1])
known = json.load(open('tests/conform-known.json'))
for e in ('.go', '.txt'):
    for cut in (len(k['keys']), len(k['keys']) - 3, len(k['keys']) - 5):
        t = dict(k, ext=e, keys=k['keys'][:cut]); w = c.nvim([t])[0]; g = c.ours('build/san/conform_drv', t)
        r = c.known_rule(known[:-1], t)
        print(e, cut, 'same' if c.same(g, w) else 'DIFF', 'older rule: ' + r['why'][:40] if r else '', '\n nvim', json.dumps(w, ensure_ascii=False)[:230], '\n ours', json.dumps(g, ensure_ascii=False)[:230])
