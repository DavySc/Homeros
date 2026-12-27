#!/bin/sh
# A cascade whose replay leaves the buffer: SEGV in move(), src/keys/mc.c:70.
# usage: crash.sh build/san/conform_drv
# Three windows, the middle one on another file; the macro q is "x, close this window".
# With one extra cursor, @q runs at the primary (its window closes, the next shows the
# same file), then again at the cursor: that replay's close lands in the other file.
d=$(mktemp -d); printf 'foo bar\nfoo bar\nfoo bar\n' > $d/a.txt; printf 'other\n' > $d/o.txt
# <C-w>s <C-w>s :e o.txt<CR> <C-w>w qq x <C-w>c q u <C-w>s Q j Q @q
keys="23 115 23 115 58 101 32 $(printf '%s' "$d/o.txt" | od -An -tu1 | tr -s ' \n' ' ') 13 23 119 113 113 120 23 99 113 117 23 115 81 106 81 64 113"
echo "$keys" | "$1" $d/a.txt; echo "exit $?"
