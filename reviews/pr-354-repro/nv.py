"""Neovim with a real UI attached (so every redraw is done as for a terminal):
a line that exactly fills an h x 20 window, wrap on, Insert at its end.
After each step: skipcol, the UI's cursor cell, and the character there."""
import sys, pynvim
LOOK = '''
local v = vim.fn.winsaveview()
local wl, wc = vim.fn.winline(), vim.fn.wincol()
local rows = {}
for r = 1, vim.fn.winheight(0) do
  local t = {}
  for c = 1, 20 do t[#t+1] = vim.fn.screenstring(r, c) end
  rows[#rows+1] = table.concat(t)
end
return {v.skipcol, wl, wc, vim.fn.screenstring(wl, wc), vim.fn.col('.'), vim.fn.mode(), table.concat(rows, '/')}
'''
def run(h, steps, extra='', text=None):
    n = pynvim.attach('child', argv=['nvim', '--embed', '--clean', '-n'])
    n.ui_attach(20, h + 1, rgb=True, ext_linegrid=True)
    n.command('set wrap nonumber noruler noshowcmd noshowmode laststatus=0 cmdheight=1 scrolloff=0 nosmoothscroll display= ' + extra)
    hw = (n.eval('winheight(0)'), n.eval('winwidth(0)'))
    if hw != (h, 20): print('h=%d: window is' % h, hw); n.close(); return
    n.current.buffer[:] = [text or ''.join(chr(97 + i % 26) for i in range(20 * h)), 'second line', 'third']
    cur = [None]
    def drain():
        # the UI's own cursor: the last grid_cursor_goto of the redraw events
        def note(name, args):
            if name == 'redraw':
                for ev in args:
                    if ev[0] == 'grid_cursor_goto': cur[0] = (ev[-1][1] + 1, ev[-1][2] + 1)
                    if ev[0] == 'flush': pass
        n.run_loop(None, note, setup_cb=lambda: n.async_call(n.stop_loop))
    for st in steps:
        if st.startswith(':'): n.command(st[1:])
        else: n.input(st)
        n.eval('1'); drain(); n.eval('1'); drain()
        r = n.exec_lua(LOOK)
        print('h=%d %-10s skipcol=%-3d winline=%d wincol=%-2d ui_cursor=%s cell=%r col=%d mode=%s | %s' % (h, st, r[0], r[1], r[2], cur[0], r[3], r[4], r[5], r[6]))
    n.close()
    print()

if __name__ == '__main__':
    for h in (2, 3, 4):
        run(h, ['A', ':redraw!', ':redraw!', ':redraw!', 'y', '<BS>', ':redraw!', ':redraw!', '<Esc>'])
        run(h, ['A', 'y', '<BS>', 'y', '<BS>', 'y', '<BS>', '<Esc>'])
