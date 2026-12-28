#!/bin/bash
# usage: rp2.sh TREE LIST OUT ; applies each plant of LIST in TREE, builds, runs its target; one line per plant in OUT; resumable
# (after /mnt/project-files/reviews/pr-358-repro/rp.sh; fuzz targets too)
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
cd "$1" || exit 1
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" /tmp/rp.bak.$$
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  rm -rf build/state
  case $target in
    test\ TESTS=*) t=${target#test TESTS=}
      if ! make -s san-objs >/tmp/rp.build.$$ 2>&1; then r="caught(build)"; cmd=
      else cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;"); fi;;
    flows*) if ! make -s build/san/homeros >/tmp/rp.build.$$ 2>&1; then r="caught(build)"; cmd=; else cmd="make -s $target"; fi;;
    *) cmd="make -s $target";;
  esac
  if [ -n "$cmd" ]; then if timeout 1200 bash -c "$cmd" >/tmp/rp.run.$$ 2>&1; then r="NOT CAUGHT"; else r="caught"; [ $? = 124 ] && r="caught(timeout)"; fi; fi
  echo "$r	$name	[$(grep -m1 -a "FAIL\|CHECK\|Error\|error:" /tmp/rp.run.$$ /tmp/rp.build.$$ 2>/dev/null | head -1 | cut -c1-140)]" >> "$3"
  cp -p /tmp/rp.bak.$$ "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
