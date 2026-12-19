#!/bin/bash
# usage: plant.sh plantsfile  (same format as tests/plants; runs test named in TESTS= directly)
cd "$(dirname "$0")/../.."
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  t=$(echo "$target" | sed -n 's/.*TESTS=\([a-z_0-9]*\).*/\1/p')
  cp "$file" /tmp/orig.sav
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
  if make -s san-objs >/tmp/pl.log 2>&1 && make -s -f reviews/pr-271-repro/one.mk T=$t >>/tmp/pl.log 2>&1
  then echo "NOT CAUGHT  $name"
  else echo "caught      $name: $(grep -m1 -E 'CHECK\(|error|FAIL' /tmp/pl.log | cut -c1-150)"; fi
  cp /tmp/orig.sav "$file"
done < "$1"
make -s san-objs
