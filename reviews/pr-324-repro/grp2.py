import json, sys
bad = (':d<CR>', ':m', ':t', ':><CR>', ':norm', ':g/', ':j', ':e!', ':1d', ':2d', ':1,3d', ':w<CR>', 'g??', '<C-k>', 'gr')
d = [x for x in json.load(open(sys.argv[1])) if not any(b in ''.join(x['case']['keys']) for b in bad)]
print(len(d), 'differences left')
for x in d[:int(sys.argv[2]) if len(sys.argv) > 2 else 50]:
    k = ''.join(x['case']['keys']); w, o = x['nvim'], x['ours']
    if 'error' in o: print('ERR', k, str(o)[:300]); continue
    i = next((i for i, (a, b) in enumerate(zip(w['lines'], o['lines'])) if a != b), None)
    print(('%-46s nvim %s %r | ours %s %r' % (k + x['case'].get('ext', ''), w['cursor'], w['lines'][i][:40] if i is not None else len(w['lines']), o['cursor'], o['lines'][i][:40] if i is not None else len(o['lines']))).encode('utf-8','backslashreplace').decode())
