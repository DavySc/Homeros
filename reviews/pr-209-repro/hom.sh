#!/bin/bash
# hom.sh DIR NLINES [PATHPREFIX]: Homeros in tmux, C-w d on each line, the screen after each
D=$1; N=$2; P=${3:+$3:}
tmux kill-session -t h 2>/dev/null
tmux new-session -d -s h -x 100 -y 30 "cd $D && PATH=$Ptools-env/bin:$PATH build/gcc/homeros a.c"
sleep ${W:-6}
for l in $(seq 1 $N); do
  tmux send-keys -t h Escape; tmux send-keys -t h "${l}G"; sleep 0.3
  tmux send-keys -t h C-w; tmux send-keys -t h ${K:-d}; sleep 0.5
  echo "== line $l"; tmux capture-pane -t h -p | sed 's/ *$//' | grep -v '^~\?$'
done
tmux kill-session -t h
