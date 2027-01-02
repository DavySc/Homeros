#!/bin/bash
# mut.sh NAME FILE OLD NEW : apply in /tmp/m1, build the driver, run both recorded replays; keeps the driver as /tmp/rv/mut/NAME
. /tmp/rv/env.sh; cd /tmp/m1 || exit 1; mkdir -p /tmp/rv/mut
cp -p "$2" /tmp/m1/mut.bak
python3 -I - "$2" "$3" "$4" <<'PY' || { echo "NOAPPLY $1"; exit 1; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
if make -s san-objs build/san/conform_drv > mut.log 2>&1; then
  cp build/san/conform_drv /tmp/rv/mut/$1
  a=$(python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json 2>&1 | tail -1)
  b=$(python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json 2>&1 | tail -1)
  echo "$1: $a | $b"
else echo "$1: does not build: $(grep error mut.log | head -2)"; fi
cp -p /tmp/m1/mut.bak "$2"; touch "$2"
