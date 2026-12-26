#!/bin/bash
# loop.sh BINARY RUNS OUTDIR [BUSY]: RUNS runs of a test binary, 3 at a time, beside BUSY busy loops; one log per run
bin=$1 n=$2 out=$3 busy=${4:-6}
mkdir -p $out
for i in $(seq $busy); do (while :; do :; done) & pids="$pids $!"; done
seq $n | xargs -P 3 -I{} sh -c "$bin 300 \$((\$(date +%s%N) % 2000000000 + {})) > $out/{}.log 2>&1; echo \$? > $out/{}.rc"
kill $pids
echo "runs $(ls $out/*.rc | wc -l) failed $(grep -L '^0$' $out/*.rc | wc -l)"
