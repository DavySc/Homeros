#!/bin/bash
# runs.sh <binary> <n> <load: number of busy loops> <tag> [per-run limit s]: n runs, one line each
bin=$1; n=$2; load=$3; tag=$4; lim=${5:-900}
pids=()
for ((i=0;i<load;i++)); do (while :; do :; done) & pids+=($!); done
trap 'kill ${pids[@]} 2>/dev/null' EXIT
for ((r=1;r<=n;r++)); do
  s=$(date +%s.%N)
  timeout $lim "$bin" >$S_OUT/$tag.$r.out 2>$S_OUT/$tag.$r.err </dev/null; rc=$?
  e=$(date +%s.%N)
  printf '%s run %d rc=%d %.1fs %s\n' "$tag" $r $rc $(echo "$e - $s" | bc) "$(grep -m1 -o 'CHECK.*\|tests/test_racket.c:[0-9]*.*' $S_OUT/$tag.$r.err | cut -c1-120)"
done
