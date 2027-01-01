# sm.py OUT [MAINOUT]: the DIFF cases of a t.py run in short (text by its first line, only the lines that differ); R = same on main
import sys, ast, json
def load(f):
    r, cur = [], None
    for l in open(f):
        if l[:5] in ('SAME ', 'DIFF '):
            cur = [l[:4], l[5:].rstrip('\n'), None, None]; r.append(cur)
        elif l.startswith('   nvim'): cur[2] = l[8:].rstrip()
        elif l.startswith('   ours'): cur[3] = l[8:].rstrip()
    return r
a = load(sys.argv[1]); m = {x[1]: x[0] for x in load(sys.argv[2])} if len(sys.argv) > 2 else {}
def split(s):
    i = s.index('] [') + 1
    return ast.literal_eval(s[:i]), s[i:].strip()
for st, case, n, o in a:
    if st != 'DIFF': continue
    t, k = case.rsplit(' | ', 1)
    tag = json.loads(t).split('\n')[0][:6]
    try:
        nl, nr = split(n); ol, orr = split(o)
        d = [(i + 1, x, y) for i, (x, y) in enumerate(zip(nl, ol)) if x != y]
        if len(nl) != len(ol): d.append(('len', len(nl), len(ol)))
        print(('R ' if m.get(case) == 'SAME' else '  ') + tag, '|', k, '\n      nvim', [(i, x) for i, x, y in d], nr, '\n      ours', [(i, y) for i, x, y in d], orr)
    except Exception as e: print(tag, '|', k, '\n     ', n[:300], '\n     ', o[:300])
