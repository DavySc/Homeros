#!/bin/bash
# fast.sh FILE TREE: each plant line of FILE applied in TREE (a built copy of
# the PR head), the sanitizer objects rebuilt, the plant's test linked and
# run alone (a "flows" plant: its make target), the file restored.
# After reviews/pr-240-repro/fast.sh.
cd "$2" || exit 1
# the Makefile's own: the editor's journal and state stay in the tree, emptied per run
export XDG_STATE_HOME=$PWD/build/state
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  case $name in \#*) continue;; esac
  cp "$file" /tmp/fast.orig
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r (%d times)' % (old, s.count(old)))
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN PLANT  $name"; continue; fi
  case $target in
  "test TESTS="*)
    T=${target#test TESTS=}
    L=$(make -n test TESTS=$T 2>/dev/null | grep 'tests/test_\$t\.c' | head -1 | sed "s/^for t in [a-z_]*; do //; s/ || exit 1;.*//; s#test_\\\$t#test_$T#g")
    if ! (make -s -j4 san-objs && eval "$L") >/tmp/plant.log 2>&1; then echo "COMPILE FAIL  $name: $(grep -m1 'error' /tmp/plant.log | cut -c1-120)";
    elif rm -rf build/state; timeout 900 ./build/san/test_$T >/tmp/plant.log 2>&1 </dev/null; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'CHECK|ERROR|runtime error|differ|want|test_' /tmp/plant.log | cut -c1-110)"; fi;;
  *)
    if (eval make -s $target) >/tmp/plant.log 2>&1 </dev/null; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'FAIL|CHECK|ERROR' /tmp/plant.log | cut -c1-110)"; fi;;
  esac
  cp /tmp/fast.orig "$file"
done < "$1"
