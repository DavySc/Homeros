#!/bin/bash
# after the chain: every unit test by itself, the rest of `test`, every flow by itself
export PATH=/usr/bin:/bin:/root/tools-env/bin:$PATH
cd /home/claude/merged || exit 1
O=/home/claude/rv/each.out; touch $O
while ! grep -qx END /home/claude/rv/chain.out; do sleep 20; done
export XDG_STATE_HOME=/home/claude/merged/build/state
for t in $(ls tests/test_*.c | sed 's#tests/test_\(.*\)\.c#\1#'); do
  grep -q " test_$t\$" $O && continue
  cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;")
  if timeout 1500 bash -c "$cmd" > /home/claude/rv/t.$t.log 2>&1; then echo "ok test_$t" >> $O; else echo "FAIL test_$t" >> $O; fi
done
r() { grep -q " $1\$" $O && return; if timeout 3000 bash -c "$2" > /home/claude/rv/t.$1.log 2>&1; then echo "ok $1" >> $O; else echo "FAIL $1" >> $O; fi; }
r replay "python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json"
r replay-mc "python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json"
r paste "python3 tests/paste.py build/san/homeros -t 40000"
r paste-b "python3 tests/paste.py -b build/san/homeros -t 10000000"
r hup "python3 tests/hup.py build/san/homeros"
r start "python3 tests/start.py build/san/homeros"
r ctrlz "python3 tests/ctrlz.py build/san/homeros"
r watch "python3 tests/watch.py build/san/homeros"
for f in tests/flow_*.txt; do r $f "make -s flows FLOWS=$f"; done
echo END >> $O
