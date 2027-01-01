#!/bin/bash
# review of PR 363: the session in Homeros's own window, under headless sway.
# usage: window.sh HOMEROS-BINARY ; leaves 1.png (before the kill) and 2.png (after the restart) in $D
H=$(realpath "$1")
D=$(mktemp -d /var/tmp/winXXXXXX)
export XDG_RUNTIME_DIR=$D/run XDG_STATE_HOME=$D/state XDG_CONFIG_HOME=$D/config XDG_DATA_HOME=$D/data
mkdir -m 700 $D/run; mkdir $D/work $D/config
unset WAYLAND_DISPLAY DISPLAY
cat > $D/sway.cfg <<'E'
output HEADLESS-1 resolution 1280x800 scale 1
default_border none
focus_on_window_activation focus
E
(WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 setsid sway -c $D/sway.cfg >$D/sway.log 2>&1 &)
for i in $(seq 50); do s=$(ls $D/run | grep '^wayland-[0-9]*$' | head -1); [ -n "$s" ] && break; sleep 0.2; done
export WAYLAND_DISPLAY=$s SWAYSOCK=$(echo $D/run/sway-ipc.*)
cd $D/work
seq 100 | sed 's/$/ line/' > long.txt; echo bee > b.txt; echo 'int main(void) { return 0; }' > c.c
tree() { swaymsg -t get_tree | python3 -I -c 'import json,sys
def w(n):
    if n.get("app_id") or n.get("name","").startswith("homeros"):
        if n.get("type") in ("con","floating_con") and not n.get("nodes"): print("  toplevel", n.get("name"), n["rect"]["width"], "x", n["rect"]["height"], "focused" if n.get("focused") else "")
    for c in n.get("nodes",[])+n.get("floating_nodes",[]): w(c)
w(json.load(sys.stdin))'; }
ASAN_OPTIONS=detect_leaks=0 $H >$D/h1.log 2>&1 &
P=$!
sleep 6
wtype ':' -k Escape; sleep 1; wtype ':' -k Escape; sleep 1
wtype -d 30 -k Escape -k Escape ':e long.txt' -k Return 40G ':vs b.txt' -k Return
sleep 0.5
wtype -d 100 -k Escape -k Escape -k space 5 2
sleep 2
echo "after SPC 5 2:"; tree; grim $D/0.png
wtype -d 30 -k Escape -k Escape ':e c.c' -k Return ':sp long.txt' -k Return 70G
sleep 2
echo "before the kill:"; tree
grim $D/1.png
kill -9 $P
sleep 0.5
ASAN_OPTIONS=detect_leaks=0 $H >$D/h2.log 2>&1 &
P=$!
sleep 6
grim $D/2.png
(timeout 10 strace -f -c -p $P -o $D/strace.txt; true); ps -o cputime= -p $P > $D/cpu1; sleep 5; ps -o cputime= -p $P > $D/cpu2
grim $D/3.png
wtype -d 50 -k Escape -k Escape -M ctrl w -m ctrl k
sleep 3
grim $D/4.png
kill -9 $P
pkill -f "sway -c $D/sway.cfg"
echo "logs:"; cat $D/h1.log $D/h2.log | head -20
echo $D
