# rr.py FILE DRV...: the DIFF cases listed in FILE (conform.py's lines) again, 3 times, in Neovim and each driver
import sys, re, json, os
sys.path.insert(0, '/home/claude/Homeros/tools')
os.environ.setdefault('NVIM', '/tmp/n13/nvim-linux-x86_64/bin/nvim')
import conform as C
cs = []
for l in open(sys.argv[1]):
    m = re.match(r'DIFF text=(".*?(?<!\\)") keys=(\[.*\])', l)
    if m: cs.append({'text': json.loads(m[1]), 'keys': json.loads(m[2]), 'mc': 1})
for i, c in enumerate(cs):
    r = []
    for _ in range(3):
        w = C.nvim([c])[0]
        r.append(['crashed' not in w and C.same(C.ours(d, c), w) for d in sys.argv[2:]])
    print(i, r)
