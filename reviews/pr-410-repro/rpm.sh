#!/bin/bash
# usage: rpm.sh TREE LIST OUT: like rp.sh for a plant with any make target (fuzz, win):
# applies the plant in TREE, runs `make -s TARGET`, puts the file back
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
. /tmp/env.sh
cd "$1" || exit 1
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp -p "$file" /tmp/rpm.bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  if timeout 1500 make -s $target > /tmp/rpm.run 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  echo "$r	$name	[$(grep -m1 -a "FAIL\|CHECK\|ERROR\|rror:\|abort" /tmp/rpm.run | cut -c1-140)]" >> "$3"
  cp -p /tmp/rpm.bak "$file"; touch "$file"
done < "$2"
echo END >> "$3"
