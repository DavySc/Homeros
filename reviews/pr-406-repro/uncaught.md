# PR 406, head 31cc3f55: four planted bugs the recorded replays do not catch

Each was built as a driver and compared with Neovim 0.12 (`one.py`, cases in the files named); the PR's driver is the same as Neovim in every case below. Plant lines: `my.txt`.

1. ops.c, gq's mincol one too low (M8): `core_mark_join(E, (size_t)l, (size_t)foundcol, ...`. Cases `m89.txt`. Text: "aaa bbb ccc ddd eee fff ggg hhh iii jjj kkk lll mmm nnn ooo ppp qqq rrr sss ttt   uuu vvv www xxx yyy zzz\nsecond line\n" (three blanks after ttt). Keys 80|ma0gqq`arX (also 81| and 82|, and 80|<C-w>s0gqq<C-w>wrX): Neovim and the PR leave the mark on line 1 (cursor 1,78), the bug moves it to 2,0.
2. ops.c, mincol one too high (M9): `(size_t)q + 1`. Same text, 83|ma0gqq`arX: Neovim and the PR 2,0, the bug 1,78; and 83|<C-w>s0gqq<C-w>wrX. With two blanks of indent before aaa, 79|ma0gqq`arX: Neovim 2,2, the bug 1,76.
3. mouse.c, the wheel's cell taken after core_mouse_win() made it the window's own (M18: the `mrow = row, mcol = col;` line moved below that call). No recorded case has "." after a wheel in a window that does not start at the screen's corner. Cases `m18.txt`. Text: 40 lines "line N ab cd ef gh ij kl mn op qr st uv wx yz ab cd ef gh ij kl mn op qr st uv wx yz ab cd ef gh ij kl mn op qr st uv wx yz end". Keys <C-w>s d <LeftMouse:14,9> <ScrollWheelRight:16,30> . and <C-w>v d <LeftMouse:2,50> <ScrollWheelRight:5,60> . : the PR as Neovim, the bug and the base (main + 395) differ.
4. edit.c, Page Up without can_cindent (M10: `can_cindent = c == KEY_PGDN`): the recorded case uses Page Down only. Cases `m10.txt`. A .go file of 40 times "func fN() {\n\tx := 1\n". Keys G r" 3gI <Tab> <PageUp> { <Esc> and G k gI <Tab> <PageUp> <PageUp> } <Esc>: the PR as Neovim, the bug and the base differ.

Not asked for:
- M3, the removed special case back in open_line() (`rest == len && !(insert && len)`): neither replay changes, which fits its removal.
- M16, `core_changing = insert` instead of `splice`: not caught, and no key sequence found where it differs from Neovim (o after CTRL-O in eight forms): trunc without insert may be unreachable (hypothesis).
- Caught: M1 (core_changing always 1), 3 differ; M11 (a drag does not move the double click's cell), 2 differ.
