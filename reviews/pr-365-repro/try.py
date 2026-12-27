# try.py TREE 'text' key key ...   (or -e EXT first): one case in Neovim and the tree's driver
import sys, json
a = sys.argv[1:]
sys.path.insert(0, a[0] + '/tools')
import conform as c
ext = None
if a[1] == '-e': ext = a[2]; a = a[:1] + a[3:]
k = {'text': a[1].encode().decode('unicode_escape').encode('latin1').decode(), 'keys': a[2:]}
if ext: k['ext'] = ext
w = c.nvim([k])[0]; g = c.ours(a[0] + '/build/san/conform_drv', k)
print('SAME' if c.same(g, w) else 'DIFFER', '| nvim', w.get('lines'), w.get('cursor'), w.get('view'), '| ours', g.get('lines'), g.get('cursor') or g, g.get('view'))
