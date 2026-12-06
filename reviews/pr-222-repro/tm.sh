#!/bin/bash
# tm.sh start "ENV" FILES | keys K... | lit TEXT | show | kill
S=rv
case $1 in
start) tmux kill-session -t $S 2>/dev/null; rm -rf /tmp/rv/state; cd ${DIR:-/tmp/rv/proj}; tmux new-session -d -s $S -x 110 -y 34 "$2 ASAN_OPTIONS=detect_leaks=0 XDG_STATE_HOME=/tmp/rv/state ${ED:-/home/claude/r222/build/gcc/homeros} $3 2>/tmp/rv/ed.err; echo EXIT \$? >> /tmp/rv/ed.err; sleep 100"; sleep 2;;
keys) shift; for k in "$@"; do tmux send-keys -t $S "$k"; sleep ${D:-0.2}; done;;
lit) shift; tmux send-keys -t $S -l "$1";;
show) tmux capture-pane -t $S -p;;
kill) tmux kill-session -t $S;;
esac
