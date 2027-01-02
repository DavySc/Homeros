# mut.py CASES DRV...: the driver's answers per case; prints cases where a later driver differs from the first
import sys, re, json
sys.path.insert(0, '/home/claude/Homeros/tools')
import conform as C
from concurrent.futures import ThreadPoolExecutor
C.CODES.update({'<Space>':32,'<C-n>':14,'<C-j>':10,'<C-c>':3})
cases = []
for l in open(sys.argv[1]):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    t, k = l.split(' | ', 1)
    cases.append({'text': t.replace('\\n', '\n').replace('\\t', '\t'), 'keys': re.findall('<[^<>]+>|.', k), 'mc': 1})
def run(d):
    with ThreadPoolExecutor(4) as x: return [json.dumps([g.get('lines'), g.get('cursor'), g.get('mc'), 'error' in g]) for g in x.map(lambda c: C.ours(d, c), cases)]
base = run(sys.argv[2])
for d in sys.argv[3:]:
    r = run(d); n = 0
    for c, a, b in zip(cases, base, r):
        if a != b:
            n += 1
            if n <= 3: print(d, json.dumps(c['text']), ''.join(c['keys']), '\n    head', a[:200], '\n    this', b[:200])
    print(d, n, 'of', len(cases), 'differ')
