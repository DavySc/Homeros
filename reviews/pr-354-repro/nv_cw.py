"""Neovim: a line two rows longer than the window, cut back by Ctrl-W to exactly the window, the cursor past its end."""
from nv import run
for h in (2, 3, 4):
    t = ''.join(chr(97 + i % 26) for i in range(20 * h - 1)) + ' ' + 'z' * 38
    run(h, ['A', '<C-w>', ':redraw', ':redraw!', ':redraw!', 'y', '<BS>', '<Esc>'], text=t)
