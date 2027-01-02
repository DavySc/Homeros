#!/bin/bash
# rc.sh TREE LIST OUT: plants with any make target and a prep command
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
cd "$1" || exit 1
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
  git stash -q 2>/dev/null; git stash drop -q 2>/dev/null
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  [ -n "$prep" ] && bash -c "$prep"
  if timeout 1500 make -s $target >/tmp/rc.run.$$ 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  echo "$r	$name	[$(grep -v '^make' /tmp/rc.run.$$ | tail -2 | tr '\n' ' ' | cut -c1-220)]" >> "$3"
  git checkout -q -- . ; touch "$file"
done < "$2"
make -s san-objs build/san/conform_drv >/dev/null 2>&1
echo "END" >> "$3"
