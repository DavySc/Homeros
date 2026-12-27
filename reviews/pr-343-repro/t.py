from lib import *
# usage: t.py text keys [text keys ...]
a = sys.argv[1:]
cs = [{'text': a[i].encode().decode('unicode_escape'), 'keys': toks([a[i+1]]), 'mc': 1} for i in range(0, len(a), 2)]
d, w, g = diff(cs)
for c, dd, ww, gg in zip(cs, d, w, g):
    print('DIFF' if dd else 'same', repr(c['text']), ''.join(c['keys']))
    if dd or 'error' in gg or os.environ.get('V'):
        print('  nvim', ww); print('  ours', {k: gg.get(k) for k in ('lines', 'cursor', 'mc', 'error', 'stderr')})
