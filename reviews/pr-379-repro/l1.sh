#!/bin/bash
# l1.sh DRV...: b then gi c at three places of four files with bytes that are not UTF-8; each driver's text beside Neovim's
cd $(mktemp -d); p=0; t=0
for f in '\xa0foo bar\n' 'caf\xe9 \xa0\xa3 x\n' '25 \xb0C\n' '\xe2\x82\xac\xac\n'; do for n in 1 2 3 4 5 6; do
printf "$f" >l.txt; timeout 9 nvim --clean --headless -n -c "e ++bad=keep ++enc=utf-8 l.txt" -c "call feedkeys(\"0${n}lib\\<Esc>gic\\<Esc>\",'tx')" -c 'w! o.txt' -c 'qa!' 2>/dev/null
for D; do printf "$f" >l.txt; echo 48 $((48+n)) 108 105 98 27 103 105 99 27 | $D l.txt | python3 -c "
import sys,re; b=sys.stdin.buffer.read(); g=re.match(rb'\{\"lines\": \[\"(.*?)\"\]',b)[1]; w=open('o.txt','rb').read().rstrip(b'\n'); print('same' if g==w else 'DIFF', sys.argv[1], ascii(g), ascii(w))" "$D"; done; done; done
