#!/usr/bin/env python3
"""marks.py DRIVER (from the repository's top, nvim on PATH): finding 3's cases, ours against Neovim.
A paste that ends in a line break, put where the last Visual area starts: gv, `< and `> after it."""
import os, sys
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()')
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
P = lambda s: '<PasteStart>' + s + '<PasteEnd>'
T = 'abc def\nghi jkl\nmno\n'
K = [['v', P('X\n'), '`', '>', 'x'], ['<C-v>', P('X\n'), 'g', 'v', 'd'], ['V', P('X\n'), 'g', 'v', 'd'], ['v', 'l', P('XYZ\n'), 'g', 'v', 'r', '#'],
     ['v', 'l', '<Esc>', '0', 'i', P('X\n'), '<Esc>', 'g', 'v', 'r', '#'],
     # the same without the last line break, typed, and put from a register: all as Neovim
     ['v', 'l', P('XYZ\nQ'), 'g', 'v', 'r', '#'], ['v', 'l', '<Esc>', '0', 'i', 'X', '<CR>', '<Esc>', 'g', 'v', 'r', '#'],
     ['j', 'v', '$', 'y', 'g', 'g', 'v', 'l', '<Esc>', 'P', 'g', 'v', 'r', '#']]
cases = [{'text': T, 'keys': k} for k in K]
for c, w in zip(cases, g['nvim'](cases)):
    o = g['ours'](sys.argv[1], c)
    print('same' if g['same'](o, w) else 'DIFF', ' '.join(c['keys']).replace('\n', '\\n'), '| nvim', w['lines'], w['cursor'], '| ours', o.get('lines'), o.get('cursor'))
