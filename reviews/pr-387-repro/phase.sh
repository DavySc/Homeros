#!/bin/bash
# phase.sh SCRIPT P: the fold phase's 3000 cases once; prints unanswered and answers differing from the kept new ones
s=$1; P=$2; export PATH=/home/claude/Homeros/tools-env/bin:$PATH; k=/home/claude/keep/new/test_keys_exAbkiYf
o=$(mktemp -d /tmp/phaseXXXXXX); cp $k/cases $k/text.h $o/; t0=$(date +%s)
seq 1 3000 | xargs -P $P -I{} timeout 20 nvim --headless --clean --cmd "let g:loaded_matchit=1" -c "lua _G.arg = vim.split('$o/text.h $o/cases $o/out.{} {}', ' ')" -c "luafile $s" 2>/dev/null
m=0; d=0; for i in $(seq 1 3000); do if [ ! -f $o/out.$i ]; then m=$((m+1)); elif ! cmp -s $o/out.$i $k/out.$i; then d=$((d+1)); fi; done
echo "$(basename $s) P=$P unanswered=$m differ=$d seconds=$(( $(date +%s) - t0 ))"; rm -rf $o
