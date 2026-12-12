#!/bin/bash
# usage: run.sh BENCH KEYS  -> prints the bench line, or FAIL
export XDG_RUNTIME_DIR=/tmp/xrd; mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
rm -f $XDG_RUNTIME_DIR/wayland-* 
WLR_BACKENDS=headless WLR_RENDERER=${REND:-pixman} WLR_RENDERER_ALLOW_SOFTWARE=1 setsid sway -c /dev/null >/tmp/sway.log 2>&1 &
SP=$!
for i in $(seq 50); do [ -S $XDG_RUNTIME_DIR/wayland-1 ] && break; sleep 0.1; done
export WAYLAND_DISPLAY=wayland-1
sleep 0.5
cp /home/claude/rv/f.c /tmp/bf.c
timeout 12 $1 /tmp/bf.c ${N:-101} > /tmp/bench.out 2>/tmp/bench.err &
BP=$!
sleep 1.5
timeout 10 wtype -d 50 $2 >/dev/null 2>&1
wait $BP; rc=$?
[ -n "$RSS" ] && true
if [ $rc = 0 ]; then cat /tmp/bench.out; cat /tmp/bench.err | head -${ERRN:-0}; else echo FAIL rc=$rc; fi
kill $SP 2>/dev/null; pkill -9 -x sway 2>/dev/null; wait 2>/dev/null
