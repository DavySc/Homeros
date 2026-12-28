#!/bin/bash
# rp.sh TREE LIST OUT: each plant of LIST applied in TREE (built), its check run; one line per plant; resumable
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
cd "$1" || exit 1
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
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
    case $target in
      "test TESTS=") make -s build/san/conform_drv >/dev/null 2>&1
        cmd="python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json && python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json";;
      test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;");;
      *) cmd="make -s $target";;
    esac
    if timeout 900 bash -c "$cmd" >/tmp/rp.run.$$ 2>&1; then r="NOT CAUGHT"; else r="caught: $(grep -m1 -E 'CHECK\(|differ|DIFF|deadly|ERROR|rror' /tmp/rp.run.$$ | cut -c1-110)"; fi
  fi
  echo "$r	$name" >> "$3"
  cp -p /tmp/rp.bak.$$ "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/conform_drv >/dev/null 2>&1
echo "END" >> "$3"
