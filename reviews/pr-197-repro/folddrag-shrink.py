#!/usr/bin/env python3
"""Shrink one case of folddrag.py's OUT.json while Neovim and the editor
still differ.  usage: folddrag-shrink.py REPO HARNESS OUT.json CASE [WORD]
(WORD: a word the harness's output must hold, e.g. "top")"""
import json, os, re, subprocess, sys, tempfile
repo, drv, f, k = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
word = sys.argv[5] if len(sys.argv) > 5 else 'case'
c = json.load(open(f))[k]
d = tempfile.mkdtemp()
def bad(c):
    json.dump([c], open(d + '/c.json', 'w'))
    subprocess.run([sys.executable, os.path.dirname(os.path.abspath(__file__)) + '/folddrag.py', repo, '1', '1', d + '/o.txt'],
                   env=dict(os.environ, CASES=d + '/c.json'), check=True)
    r = subprocess.run([drv, d + '/o.txt', '-v'], capture_output=True)
    out = r.stderr.decode('latin-1')
    if 'Sanitizer' in out: return True
    ls = out.split('\n')
    for i, l in enumerate(ls):
        if l.startswith('case'):   # the first difference decides; NOTJ=1: not the fold drawn from its last line
            if os.environ.get('NOTJ') and ' row 0:' in l and re.search(r'\+-+ +1 line', ls[i + 1]): return False
            return word in l
    return False
assert bad(c)
def groups(t):   # a press with its drags, release and Esc goes as one
    g, i = [], 0
    while i < len(t):
        j = i + 1
        if t[i][0] == 'm' and t[i][1] == 0:
            while j < len(t) and (t[j][0] == '\x1b' or (t[j][0] == 'm' and t[j][1])): j += 1
        g.append(t[i:j]); i = j
    return g
ch = True
while ch:
    ch = False
    g = groups(c['tokens'])
    for i in range(len(g)):
        t = dict(c, tokens=sum(g[:i] + g[i + 1:], []))
        if bad(t): c = t; ch = True; break
    if ch: continue
    for i, t0 in enumerate(c['tokens']):   # single drags
        if t0[0] == 'm' and t0[1] == 1:
            t = dict(c, tokens=c['tokens'][:i] + c['tokens'][i + 1:])
            if bad(t): c = t; ch = True; break
    if ch: continue
    lines = c['text'].split('\n')
    for i in range(len(lines) - 1, 0, -1):   # lines from the end
        if len(lines) > 2:
            t = dict(c, text='\n'.join(lines[:i] + lines[i + 1:]), levels=c['levels'][:i] + c['levels'][i + 1:])
            n = max(1, t['text'].count('\n') + (not t['text'].endswith('\n')))
            if len(t['levels']) >= n and all(x[0] not in 'cog' or x[1] < n for x in t['tokens']) and bad(t): c = t; ch = True; break
bad(c)
json.dump([c], open(f + '.case%d.json' % k, 'w'))
print(json.dumps(c))
print(open(d + '/o.txt', encoding='latin-1').read() if os.environ.get('SHOW') else '')
