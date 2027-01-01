#!/bin/bash
# stress.sh SCRIPT CASE RUNS P: the one fold case RUNS times, P at a time; prints "errors seen" counts and hung
s=$1; c=$2; n=$3; P=$4; export PATH=/home/claude/Homeros/tools-env/bin:$PATH
o=$(mktemp -d /tmp/stressXXXXXX); cp /home/claude/keep/new/test_keys_exAbkiYf/{cases,text.h} $o/
seq 1 $n | xargs -P $P -I{} bash -c "mkdir $o/{}; timeout 20 nvim --headless --clean --cmd 'let g:loaded_matchit=1' -c \"lua _G.arg = vim.split('$o/text.h $o/cases $o/{}/out $c', ' ')\" -c 'luafile $s' 2>/dev/null"
hung=0; for i in $(seq 1 $n); do [ -f $o/$i/out ] || hung=$((hung+1)); done
echo "$(basename $s) runs=$n hung=$hung answers: $(cat $o/*/out 2>/dev/null | md5sum | cut -c1-0)$(for i in $(seq 1 $n); do [ -f $o/$i/out ] && md5sum < $o/$i/out; done | sort | uniq -c | awk '{printf "%s x %s; ", $1, substr($2,1,6)}')"
for i in $(seq 1 $n); do [ -f $o/$i/out ] && head -1 $o/$i/out; done | sort | uniq -c | tr '\n' ';'; echo
rm -rf $o
