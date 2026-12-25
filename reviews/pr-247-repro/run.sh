#!/bin/bash
# run.sh FILE: each plant of FILE in /tmp/rv/wt (built), one after another
. /tmp/rv/env.sh
cd /tmp/rv/wt
out=/tmp/rv/pl/$(basename $1 .txt).out
: > $out
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  git checkout -q -- src include tests
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN  $name" >> $out; continue; fi
  if eval timeout 900 make -s $target > /tmp/rv/pl/last.log 2>&1; then echo "NOT CAUGHT  $name" >> $out
  else why=$(grep -P 'CHECK\(|FAIL|rror|C# [0-9]+' /tmp/rv/pl/last.log | head -1 | cut -c1-160); echo "caught  $name :: $why" >> $out; fi
done < $1
git checkout -q -- src include tests
echo DONE >> $out
