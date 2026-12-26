#!/usr/bin/env python3
# usage: one.py DRIVER 'text' keys [ext] ...  ; prints nvim's and ours for each key string (a NUL byte in keys = literal <)
import sys, json, os
src = open('/home/claude/pr/tools/conform.py').read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': '/home/claude/pr/tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
g['CODES'].update({'<C-%s>' % chr(c + 96): c for c in range(1, 27) if '<C-%s>' % chr(c + 96) not in g['CODES']}, **{'<C-@>': 0, '<C-^>': 30})
drv, text = sys.argv[1], sys.argv[2].encode().decode('unicode_escape').encode('latin1').decode()
ext = os.environ.get('EXT')
cs = [dict({'text': text, 'keys': [k]}, **({'ext': ext} if ext else {})) for k in sys.argv[3:]]
for c, w in zip(cs, g['nvim'](cs)):
    o = g['ours'](drv, c)
    print('%s %s' % ('same' if g['same'](o, w) else 'DIFF', c['keys'][0]))
    if not g['same'](o, w) or os.environ.get('V'):
        print('   nvim', w['cursor'], w['lines'][:int(os.environ.get('L', 8))]); print('   ours', o.get('cursor'), o.get('lines', o)[:int(os.environ.get('L', 8))] if 'lines' in o else o)
