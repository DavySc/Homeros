#!/bin/bash
# run.sh SCRIPT OUTROOT [P]: every kept case of every phase through SCRIPT
s=$1; o=$2; P=${3:-32}; export PATH=/home/claude/Homeros/tools-env/bin:$PATH
for d in /home/claude/keep/new/*; do
  b=$(basename $d); mkdir -p $o/$b; cp $d/cases $d/text* $o/$b/
  if [ -f $d/text.h ]; then
    seq 1 3000 | xargs -P $P -I{} timeout 20 nvim --headless --clean --cmd "let g:loaded_matchit=1" -c "lua _G.arg = vim.split('$o/$b/text.h $o/$b/cases $o/$b/out.{} {}', ' ')" -c "luafile $s" 2>/dev/null
  else
    seq 1 3000 | xargs -P $P -I{} timeout 20 nvim --headless --clean --cmd "let g:loaded_matchit=1" -l $s $o/$b/text $o/$b/cases $o/$b/out.{} {} 2>/dev/null
  fi
done
