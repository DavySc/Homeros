#!/bin/bash
# fast.sh PLANTFILE: each plant on src/snip/snip.c or tests in the copy /home/claude/pl, its test alone
. /tmp/env.sh
cd /home/claude/pl
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue; case $name in \#*) continue;; esac
  T=${target#test TESTS=}
  cp $file /tmp/plant.bak
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN        $name"; continue; fi
  if timeout 300 bash /tmp/mk-$T.sh > /tmp/plant.log 2>&1; then echo "NOT CAUGHT    $name"
  elif grep -Eq '\.[ch]:[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|undefined reference|ld returned' /tmp/plant.log; then echo "BUILD BROKE   $name"
  else echo "caught        $name   ($(grep -m1 -o 'tests/test_[a-z_]*.c:[0-9]*\|AddressSanitizer[^ ]*\|runtime error' /tmp/plant.log | head -1))"; fi
  cp /tmp/plant.bak $file
done < "$1"
