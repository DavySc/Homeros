import sys, json
sys.path.insert(0, '/tmp/rv/lane/tools')
import conform as c
drv = '/tmp/rv/ab/drv'
known = json.load(open('/tmp/rv/lane/tests/conform-known.json'))
for line in sys.stdin:
    if not line.strip(): continue
    q = json.loads(line)
    w = c.nvim([q])[0]; g = c.ours(drv, q)
    k = c.known_rule(known, q, w=w)
    print(json.dumps(q, ensure_ascii=False)); print('  nvim', ascii(w.get('lines')), w.get('cursor'), 'split' if c.split(w) else ''); print('  ours', ascii(g.get('lines')), g.get('cursor') or g, 'SAME' if c.same(g, w) else 'DIFF', 'known: ' + k['why'][:60] if k else 'unknown')
