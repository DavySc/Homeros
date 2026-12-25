#!/bin/bash
# plant.sh NAME FILE OLD NEW TEST...: plants a bug in /home/claude/pr2 (¶ = newline), runs the unit tests named
# (or "frama"), says CAUGHT or NOT CAUGHT, and takes the bug out again
. /tmp/rv/env.sh; cd /home/claude/pr2 || exit 1
name=$1 file=$2 old=$3 new=$4; shift 4
python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; exit 1; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply (%d times): %r' % (s.count(old), old))
open(p, 'w').write(s.replace(old, new))
PY
res="NOT CAUGHT"
for t in "$@"; do
  if [ $t = frama ]; then make -s frama > /tmp/rv/plant.log 2>&1 || { res="CAUGHT by frama ($(grep -m1 -i "proved\|goals\|timeout\|unknown" /tmp/rv/plant.log | cut -c1-80))"; break; }
  elif [ $t = replay ]; then
    make -s san-objs > /tmp/rv/plant.log 2>&1 || { res="BUILD FAILED"; break; }
    /tmp/rv/link.sh /home/claude/pr2 tests/conform_drv.c /tmp/rv/plant_drv >> /tmp/rv/plant.log 2>&1 || { res="BUILD FAILED"; break; }
    timeout 900 python3 tools/conform.py /tmp/rv/plant_drv --replay tests/conform-recorded.json > /tmp/rv/plant_run.log 2>&1 || { res="CAUGHT by the recorded Neovim traces ($(tail -n 1 /tmp/rv/plant_run.log | cut -c1-80))"; break; }
  else
    make -s san-objs > /tmp/rv/plant.log 2>&1 || { res="BUILD FAILED"; break; }
    /tmp/rv/link.sh /home/claude/pr2 tests/test_$t.c /tmp/rv/plant_$t >> /tmp/rv/plant.log 2>&1 || { res="BUILD FAILED"; break; }
    (cd /home/claude/pr2 && rm -rf /tmp/rv/ph && mkdir /tmp/rv/ph && HOME=/tmp/rv/ph XDG_STATE_HOME=/tmp/rv/ph timeout 600 /tmp/rv/plant_$t > /tmp/rv/plant_run.log 2>&1); rc=$?
    [ $rc != 0 ] && { res="CAUGHT by test_$t (exit $rc: $(grep -m1 "FAIL\|ERROR\|rror\|differ\|check" /tmp/rv/plant_run.log | cut -c1-90))"; break; }
  fi
done
git checkout -q -- "$file"
echo "$res  $name"
