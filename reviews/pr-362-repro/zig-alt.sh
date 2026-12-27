#!/bin/bash
# usage: zig-alt.sh MAIN_TREE PR_TREE N OUT ; tests/flow_zig.txt alternately on both, N times each
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
for i in $(seq 1 $3); do for t in "$1" "$2"; do
  cd $t && s=$(date +%s) && XDG_STATE_HOME=$t/build/state ./build/san/flow build/san/homeros tests/flow_zig.txt > /tmp/zig-alt.log 2>&1; rc=$?
  echo "$(basename $t) run $i rc=$rc $(( $(date +%s)-s ))s load $(cut -d' ' -f1 /proc/loadavg) $(grep -m1 FAIL /tmp/zig-alt.log | cut -c1-70)" >> $4
done; done; echo END >> $4
