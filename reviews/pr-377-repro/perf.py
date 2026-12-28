import sys, time, os, re, subprocess, tempfile, json
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ['NVIM'] = '/tmp/n13/nvim-linux-x86_64/bin/nvim'
import conform as C
for n in (1000, 2000, 4000, 8000):
    for keys in ('zqj', 'zqw', 'zq*'):
        text = 'foo bar baz\n' * n
        c = {'text': text, 'keys': re.findall('<[^<>]+>|.', keys), 'mc': 1}
        t = time.time(); g = C.ours('/tmp/rv/drv', c); to = time.time() - t
        t = time.time(); w = C.nvim([c])[0]; tn = time.time() - t
        print(n, keys, 'ours %.2fs (%s cursors)' % (to, len(g.get('mc', [])) if 'mc' in g else g), 'nvim %.2fs (%s)' % (tn, len(w.get('mc', [])) if 'mc' in w else w), 'same' if C.same(g, w) else 'DIFF', flush=True)
