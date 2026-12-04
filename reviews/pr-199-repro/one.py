#!/usr/bin/env python3
# one.py DRIVER TEXT KEY...   one Racket case in Neovim and in the driver
import sys, os, importlib.util
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, 'conform_rkt.py')).read().replace('\nmain()\n', '\n')
m = {}; exec(compile(src, 'conform_rkt', 'exec'), m)
c = {'text': sys.argv[2].encode().decode('unicode_escape').encode('latin-1').decode(), 'keys': sys.argv[3:], 'ext': os.environ.get('EXT', '.rkt')}
w = m['nvim']([c])[0]; g = m['ours'](sys.argv[1], c)
print('nvim', w['lines'], w['cursor']); print('ours', g.get('lines'), g.get('cursor') or g)
print('SAME' if m['same'](g, w) else 'DIFF')
