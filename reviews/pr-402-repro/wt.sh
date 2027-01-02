#!/bin/bash
# wt.sh TREE LIST OUT: each `win WIN=tools` plant applied in TREE, src/tools/check.sh run, the file put back
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
cd "$1" || exit 1
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  if [ "$name" != CONTROL ]; then
  cp -p "$file" /tmp/wt.bak.$$
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  fi
  rm -rf build/win/prefix-tools/drive_c/users/root/AppData/Local/Temp/homeros-pick
  if timeout 900 bash src/tools/check.sh > /tmp/wt.run.$$ 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  echo "$r	$name	$(grep -a -m1 'CHECK\|error:\|exception' /tmp/wt.run.$$ | cut -c1-90)" >> "$3"
  [ "$name" != CONTROL ] && { cp -p /tmp/wt.bak.$$ "$file"; touch "$file"; }
done < "$2"
echo END >> "$3"
