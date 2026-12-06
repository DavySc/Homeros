#!/bin/bash
# 5 runs: ./homeros with no file under headless sway (pixman), /proc/PID/status 3 s after start
export XDG_RUNTIME_DIR=/tmp/xdg227; mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
sway -c /dev/null >/tmp/sway.log 2>&1 & SW=$!
sleep 3
export WAYLAND_DISPLAY=$(ls $XDG_RUNTIME_DIR | grep '^wayland-[0-9]*$' | head -1)
export SWAYSOCK=$(ls $XDG_RUNTIME_DIR/sway-ipc.* | head -1)
echo "display $WAYLAND_DISPLAY"; swaymsg -t get_outputs | grep -A6 current_mode | tr -d '\n '; echo
cd /tmp/empty227 2>/dev/null || { mkdir /tmp/empty227; cd /tmp/empty227; }
for i in 1 2 3 4 5; do
  $1 >/dev/null 2>&1 & P=$!
  sleep 3
  swaymsg -t get_tree | python3 -c "import json,sys
def w(n):
    if n.get('pid'): print('win',n['pid'],n['rect']['width'],n['rect']['height'])
    for c in n.get('nodes',[])+n.get('floating_nodes',[]): w(c)
w(json.load(sys.stdin))"
  awk -v r=$i '/VmRSS|RssAnon|RssFile|RssShmem/{a[$1]=$2} END{print "run",r,"VmRSS",a["VmRSS:"],"anon",a["RssAnon:"],"file",a["RssFile:"],"shmem",a["RssShmem:"],"without",a["VmRSS:"]-a["RssShmem:"]}' /proc/$P/status
  [ $i = 1 ] && grep -E "^[0-9a-f-]+ .*(memfd|shm|SYSV|/dev/shm| \(deleted\))" /proc/$P/maps | head
  kill $P; wait $P 2>/dev/null; sleep 1
done
kill $SW
