#!/bin/bash
# usage: p1.sh NAME OLD NEW CMD... : apply a one-off plant to src/tty/tty.c in the probe tree, rebuild, run CMD, restore
cd /home/claude/probe
name=$1; old=$2; new=$3; shift 3
cp -p src/tty/tty.c /tmp/p1.bak
python3 -I - "$old" "$new" <<'PY' || { echo "NOAPPLY $name"; exit 1; }
import sys
s=open('src/tty/tty.c').read()
if s.count(sys.argv[1])!=1: sys.exit(1)
open('src/tty/tty.c','w').write(s.replace(sys.argv[1],sys.argv[2]))
PY
if make -s san-objs build/san/homeros >/tmp/p1.build 2>&1; then
  if timeout 900 bash -c "$*" >/tmp/p1.run 2>&1; then echo "NOT CAUGHT $name"; else echo "caught $name: $(grep -m1 -i 'fail\|error' /tmp/p1.run | cut -c1-150)"; fi
else echo "caught(build) $name"; fi
cp -p /tmp/p1.bak src/tty/tty.c; touch src/tty/tty.c
