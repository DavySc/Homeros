#!/bin/bash
# fast2.sh FILE TREE NET [TEST]: each plant of FILE applied in TREE, the objects
# rebuilt, tests/test_TEST.c (sql_editor) linked and run alone beside the
# server pair of container NET, the tree restored.  From fast.sh, the tree and the servers named so three run side by side
. /home/claude/env.sh
T=${4:-sql_editor}
cd "$2" || exit 1
L=$(make -n test TESTS=$T 2>/dev/null | grep 'tests/test_\$t\.c' | head -1 | sed "s/^for t in [a-z_]*; do //; s/ || exit 1;.*//; s#test_\\\$t#test_$T#g")
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  case "$name" in \#*) continue;; esac
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r (%d times)' % (old, s.count(old)))
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN PLANT  $name"; continue; fi
  if ! (make -s -j2 san-objs && eval "$L") >/tmp/plant.$3.log 2>&1; then echo "COMPILE FAIL  $name: $(grep -m1 'error' /tmp/plant.$3.log | cut -c1-120)";
  elif timeout 900 docker run --rm --network container:$3 --privileged -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -v /:/host postgres:17 chroot /host bash -c "cd $PWD && ./build/san/test_$T" >/tmp/plant.$3.log 2>&1 </dev/null; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'CHECK\(|ERROR|runtime error|Timeout' /tmp/plant.$3.log | cut -c1-110)"; fi
  git checkout -q src tests
done < "$1"
echo SHARD_DONE
