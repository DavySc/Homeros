from lib import *
a = sys.argv[1:]
for i in range(0, len(a), 2):
    c = {'text': a[i].encode().decode('unicode_escape'), 'keys': toks([a[i+1]]), 'mc': 1}
    g = ours(DRV, c)
    print(a[i+1], {k: g.get(k) for k in ('lines', 'cursor', 'mc', 'error')})
    if 'stderr' in g: print(g['stderr'][:1500] if os.environ.get('HEADERR') else g['stderr'][-1200:])
