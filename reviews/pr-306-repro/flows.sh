#!/bin/bash
# usage: flows.sh SCRIPT [at-once [rounds]]: a flow run at-once at a time, in a built checkout; prints passes and where it failed
f=$1; n=${2:-8}; r=${3:-3}; d=$(mktemp -d)
for a in $(seq $r); do for i in $(seq $n); do (./build/san/flow build/san/homeros $f > $d/$a-$i.log 2>&1; echo $? > $d/$a-$i.rc) & done; wait; done 2>/dev/null
cat $d/*.rc | sort | uniq -c; grep -h FAIL $d/*.log | sort | uniq -c
