#!/bin/bash
# old mini flow N times on the probed editor + probed driver; keeps the probe log of each failure
cd /tmp/r274/wt; export PATH=$PWD/tools-env/bin:$PATH ZIG_GLOBAL_CACHE_DIR=/tmp/r274/zgc
for i in $(seq $1); do rm -f /tmp/r274/p.txt
  if PROBE=/tmp/r274/p.txt ./build/san/flow build/san/homeros /tmp/r274/mini_${2:-old}.txt >/dev/null 2>&1; then echo ok; else echo FAIL; cp /tmp/r274/p.txt /tmp/r274/probe_fail_$i.txt; fi
done | sort | uniq -c
