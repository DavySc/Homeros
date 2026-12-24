#!/usr/bin/env python3
# usage: red.py DRIVER cases.json : shortens each case's keys (one token at a time) while Neovim and the driver still differ
import sys, json, os
src = open('/home/claude/pr/tools/conform.py').read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': '/home/claude/pr/tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
def differ(c):
    w = g['nvim']([c])[0]; o = g['ours'](sys.argv[1], c)
    return (w, o) if not g['same'](o, w) else None
OUT = []
for c in json.load(open(sys.argv[2])):
    keys = list(c['keys']); changed = True
    if not differ(c): print('no longer differs', keys); continue
    while changed:
        changed = False
        for i in range(len(keys)):
            t = keys[:i] + keys[i + 1:]
            if differ(dict(c, keys=t)): keys = t; changed = True; break
    w, o = differ(dict(c, keys=keys))
    print('KEYS', ''.join(keys), '| nvim', w['cursor'], '| ours', o.get('cursor', o), '| lines same' if w['lines'] == o.get('lines') else '| lines differ'); OUT.append({'text': c['text'], 'keys': keys, 'nvim': w, 'ours': o})

json.dump(OUT, open(sys.argv[2].replace('.json', '-red.json'), 'w'), ensure_ascii=True, indent=0)
