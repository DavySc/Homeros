#!/bin/bash
# usage: rp.sh TREE LIST OUT ; one line per plant in OUT; resumable; own HOME per tree
export PATH=/tmp/tools-env/bin:/usr/bin:/bin:$PATH
cd "$1" || exit 1
export HOME=$1.home; mkdir -p $HOME
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cut -f2 "$3" | grep -qxF -- "$name" && continue
  cp -p "$file" /tmp/rp.bak.$$
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if ! make -s san-objs >/tmp/rp.build.$$ 2>&1; then r="caught(build)"
  else
    t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;")
    if timeout 900 bash -c "$cmd" >/tmp/rp.run.$$ 2>&1; then r="NOT CAUGHT"; else r="caught: $(grep -m1 -a 'FAIL\|CHECK\|rror\|:[0-9]*:' /tmp/rp.run.$$ | head -c 150)"; fi
  fi
  echo "$r	$name" >> "$3"
  cp -p /tmp/rp.bak.$$ "$file"; touch "$file"
done < "$2"
make -s san-objs >/dev/null 2>&1
echo "END" >> "$3"
