#!/bin/bash
. /tmp/rv/env.sh; cd /home/claude/Homeros
N=${1:-8}; B=${2:-12}
pids=; for i in $(seq $B); do (while :; do :; done) & pids="$pids $!"; done
for i in $(seq $N); do for v in "" _old; do s=$(date +%s)
  timeout 1500 ./build/san/test_sql_editor$v >/tmp/rv/load$v.$i.log 2>&1; rc=$?
  echo "load$v run $i rc=$rc $(( $(date +%s) - s ))s $(grep -a -m1 'CHECK(' /tmp/rv/load$v.$i.log | cut -c1-150)" >> /tmp/rv/load.out
done; done
kill $pids; echo END >> /tmp/rv/load.out
