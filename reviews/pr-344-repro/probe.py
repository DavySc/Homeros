# probe.py DRV...: cases from stdin (JSON list) in Neovim and each driver
import json, sys
sys.path.insert(0, '/home/claude/pr344/tools')
import conform as C
cases = json.load(sys.stdin)
want = C.nvim(cases)
gots = [[C.ours(d, c) for c in cases] for d in sys.argv[1:]]
for i, (c, w) in enumerate(zip(cases, want)):
    tags = ['same' if C.same(g[i], w) else 'DIFF' for g in gots]
    print(' '.join(tags), json.dumps(c['text'], ensure_ascii=False), ' '.join(c['keys']), c.get('ext', ''))
    if 'DIFF' in tags:
        print('   nvim', w.get('lines'), w.get('cursor'))
        for d, g in zip(sys.argv[1:], gots): print('   %s' % d.split('-')[-1], g[i].get('lines'), g[i].get('cursor'), g[i].get('error', ''))
