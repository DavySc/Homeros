#!/bin/bash
# alternates: PR's flow driver vs the frame-checking driver, both on the OLD flow (no sleep), N times
cd /tmp/r274/wt; export PATH=$PWD/tools-env/bin:$PATH ZIG_GLOBAL_CACHE_DIR=/tmp/r274/zgc
a=0; b=0
for i in $(seq $1); do
  /home/claude/Homeros/build/san/flow build/san/homeros /tmp/r274/mini_old.txt >/dev/null 2>&1 || a=$((a+1))
  ./build/san/flow build/san/homeros /tmp/r274/mini_old.txt >/tmp/r274/b.log 2>&1 || { b=$((b+1)); cp /tmp/r274/b.log /tmp/r274/bfail_$i.log; }
done
echo "runs=$1 pr_driver_fail=$a frame_driver_fail=$b"
