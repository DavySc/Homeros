"""Neovim with no UI attached (nvim --headless, as tools/conform.py runs it): the same state under :redraw!"""
import pynvim
for h in (1, 2, 3, 4):
    n = pynvim.attach('child', argv=['nvim', '--embed', '--headless', '--clean', '-n'])
    n.command('set wrap nonumber laststatus=0 cmdheight=1 scrolloff=0 columns=20 lines=%d' % (h + 1))
    n.current.buffer[:] = ['x' * (20 * n.eval('winheight(0)')), 'second line']
    out = ['%dx%d' % (n.eval('winheight(0)'), n.eval('winwidth(0)'))]
    for st in ['A', ':redraw!', ':redraw!', ':redraw!', ':redraw!', 'y', '<BS>', ':redraw!', ':redraw!']:
        if st[0] == ':': n.command(st[1:])
        else: n.input(st)
        n.command('redraw')
        v = n.exec_lua('return {vim.fn.winsaveview().skipcol, vim.fn.winline(), vim.fn.wincol(), vim.fn.screenstring(vim.fn.winline(), vim.fn.wincol())}')
        out.append('%s skipcol=%d cursor=(%d,%d) on %r' % (st, *v))
    print('rows asked %d: ' % h + '; '.join(out)); n.close()
