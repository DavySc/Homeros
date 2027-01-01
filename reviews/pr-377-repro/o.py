# o.py TEXT KEYS [DRV]: the driver alone
import sys, re, os
sys.path.insert(0, '/home/claude/Homeros/tools')
import conform as C
C.CODES.update({'<Space>':32,'<C-n>':14,'<C-j>':10,'<C-c>':3})
c = {'text': sys.argv[1].replace('\\n', '\n').replace('\\t', '\t'), 'keys': re.findall('<[^<>]+>|.', sys.argv[2]), 'mc': 1}
g = C.ours(sys.argv[3] if len(sys.argv) > 3 else '/tmp/rv/drv', c)
print(g.get('lines'), g.get('cursor'), g.get('mc'), g.get('stderr', '')[:1500] if 'error' in g else '')
