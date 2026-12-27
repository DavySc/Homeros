import json,sys
src = open('/home/claude/pr/tools/conform.py').read().rsplit('\nmain()', 1)[0]
g = {'__name__': 'conform', '__file__': '/home/claude/pr/tools/conform.py'}
exec(compile(src, 'conform.py', 'exec'), g)
g['CODES'].update({'<C-%s>' % chr(c + 96): c for c in range(1, 27) if '<C-%s>' % chr(c + 96) not in g['CODES']})
def show(keys,text,drvs=('./drv-pr2','./drv-base'),ext=None):
    c={'text':text,'keys':keys}
    if ext: c['ext']=ext
    w=g['nvim']([c])[0]
    print(''.join(keys),'| nvim',w['cursor'],w['lines'][:4])
    for d in drvs:
        o=g['ours'](d,c); print('   ',d,o.get('cursor'),o.get('lines',o)[:4] if 'lines' in o else o, 'SAME' if g['same'](o,w) else 'DIFF')
