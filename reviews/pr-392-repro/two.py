import sys, json
sys.path.insert(0, '/tmp/rv/ab')
import conform_old as o, conform_new as c
drv = '/tmp/rv/lane/build/san/conform_drv'
for line in sys.stdin:
    if not line.strip(): continue
    q = json.loads(line)
    a = o.nvim([q])[0]; b = c.nvim([q])[0]; g = c.ours(drv, q)
    print(json.dumps(q, ensure_ascii=False)[:200]); print('  old ', ascii(a)[:300]); print('  new ', ascii(b)[:300], 'SAME' if a == b else 'NVIM ANSWERS DIFFER'); print('  ours', ascii(g)[:300], 'ours=old' if c.same(g, a) else 'ours!=old', 'ours=new' if c.same(g, b) else 'ours!=new')
