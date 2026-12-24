#!/bin/bash
# tm.sh start FILE | keys K... | show | kill
S=rv
case $1 in
start) tmux kill-session -t $S 2>/dev/null; cd /tmp/rv/proj; tmux new-session -d -s $S -x 100 -y 30 "ASAN_OPTIONS=detect_leaks=0 XDG_STATE_HOME=/tmp/rv/state ${ED:-/home/claude/pr205/build/san/homeros} $2 2>/tmp/rv/ed.err; echo EXIT \$? >> /tmp/rv/ed.err; sleep 100";;
keys) shift; for k in "$@"; do tmux send-keys -t $S "$k"; sleep ${D:-0.15}; done;;
lit) shift; tmux send-keys -t $S -l "$1";;
show) tmux capture-pane -t $S -p;;
kill) tmux kill-session -t $S;;
esac
