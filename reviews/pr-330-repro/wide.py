#!/usr/bin/env python3
"""wide.py DRIVER N SEED...: of N gen_paste() cases a seed, those that only the new half of the widened known rule
matches ([2-9]cc[^<]*[yc]<PasteStart>): how many differ from Neovim, and whether the cc before the paste went
through in Neovim (then the y or c is typed text) or failed (then it is a half command, the rule's reason).
The cc went through when a 0 typed after it changes the text."""
import sys, re, random, json
sys.path.insert(0, 'tools'); import conform
drv, n = sys.argv[1], int(sys.argv[2])
new = re.compile(r'[2-9]cc[^<]*[yc]<PasteStart>'); old = re.compile(r'<C-w><PasteStart>')
tot = [0, 0, 0, 0]
for seed in map(int, sys.argv[3:]):
    r = random.Random(seed * 7919 + 6)
    m = [c for c in (conform.gen_paste(r) for _ in range(n)) if new.search(''.join(c['keys'])) and not old.search(''.join(c['keys']))]
    def cut(c, extra):   # the keys up to the last cc that the rule's match starts at
        k = c['keys']
        for i in range(len(k) - 1, 0, -1):
            if k[i] == 'cc' and k[i - 1] in list('23456789') and new.match(''.join(k[i - 1:])): return dict(c, keys=k[:i + 1] + extra)
        return None
    pre = [x for c in m for x in (cut(c, ['<Esc>']), cut(c, ['0', '<Esc>']))]
    if None in pre: sys.exit('no cc found')
    want = conform.nvim(m + pre); got = [conform.ours(drv, c) for c in m]
    for i, c in enumerate(m):
        went = want[len(m) + 2 * i].get('lines') != want[len(m) + 2 * i + 1].get('lines')
        diff = not conform.same(got[i], want[i])
        tot[2 * went + diff] += 1
        if went and diff: print('  CC WENT THROUGH AND IT DIFFERS seed %d text=%s keys=%s' % (seed, json.dumps(c['text'], ensure_ascii=False), json.dumps(c['keys'], ensure_ascii=False)))
print('%d seeds of %d cases: cc failed: %d same, %d differ; cc went through: %d same, %d differ' % (len(sys.argv) - 3, n, *tot))
