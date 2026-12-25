#!/bin/bash
# nv.sh FILE KEYS: nvim's cursor after the keys
. /tmp/rv/env.sh
cp "$1" /tmp/rv/dd/nv.txt
nvim --headless -u NONE -n --cmd 'set noswapfile' /tmp/rv/dd/nv.txt -c "call cursor(1,1)" -c "silent! call feedkeys(\"$2\", 'x')" -c 'echo getpos(".") | echo "" | qa!' 2>&1 | tr -d '\r'; echo
