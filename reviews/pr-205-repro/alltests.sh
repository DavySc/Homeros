#!/bin/bash
# every unit test by name against the sanitizer objects; one line per test
cd /home/claude/pr205
export PATH=$PWD/tools-env/bin:$PATH XDG_STATE_HOME=$PWD/build/state
L=$(cat /tmp/rv/linkline.txt)
for f in tests/test_*.c; do t=${f#tests/test_}; t=${t%.c}
  cmd=${L//\$t/$t}
  if ! eval "$cmd" > /tmp/rv/t_$t.log 2>&1; then echo "LINKFAIL $t"; continue; fi
  rm -rf build/state
  if timeout 1200 build/san/test_$t >> /tmp/rv/t_$t.log 2>&1; then echo "ok $t"; else echo "FAIL $t"; fi
done
echo ALLDONE
