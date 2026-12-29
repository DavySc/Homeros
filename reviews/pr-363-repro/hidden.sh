#!/bin/bash
# review of PR 363, third pass: does the loop spin when a change comes while the window
# is hidden (no frame callback)?  usage: hidden.sh HOMEROS-BINARY ; prints clock ticks used in 5 s
H=$(realpath "$1")
D=$(mktemp -d /var/tmp/hidXXXXXX)
export XDG_RUNTIME_DIR=$D/run XDG_STATE_HOME=$D/state XDG_CONFIG_HOME=$D/config XDG_DATA_HOME=$D/data
mkdir -m 700 $D/run; mkdir $D/work $D/config
unset WAYLAND_DISPLAY DISPLAY
printf 'output HEADLESS-1 resolution 1280x800 scale 1\ndefault_border none\n' > $D/sway.cfg
(WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 setsid sway -c $D/sway.cfg >$D/sway.log 2>&1 &)
for i in $(seq 50); do s=$(ls $D/run | grep '^wayland-[0-9]*$' | head -1); [ -n "$s" ] && break; sleep 0.2; done
export WAYLAND_DISPLAY=$s SWAYSOCK=$(echo $D/run/sway-ipc.*)
cd $D/work
echo 'int main(void) { return 0; }' > c.c
ASAN_OPTIONS=detect_leaks=0 $H c.c >$D/h1.log 2>&1 &
P=$!
sleep 6
swaymsg workspace 2 >/dev/null
sleep 2
for i in 1 2 3; do echo "int v$i;" >> c.c; sleep 2; done
t() { awk '{print $14+$15}' /proc/$P/stat; }
a=$(t); sleep 5; b=$(t)
echo "ticks in 5 s, window hidden, after three changes on disk: $((b-a))"
swaymsg workspace 1 >/dev/null; sleep 2; grim $D/back.png
kill -9 $P; pkill -f "sway -c $D/sway.cfg"; echo $D
