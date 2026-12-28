#!/bin/bash
# usage: rp.sh TREE LIST OUT ; one line per plant in OUT; resumable. Own HOME per tree.
export PATH=/usr/bin:/bin:$PATH SQL_PG_PASSWORD=Homeros_Test1 SQL_SA_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
cd "$1" || exit 1
export HOME=/tmp/home.$(basename "$1") TMPDIR=/tmp/tmp.$(basename "$1"); mkdir -p $HOME $TMPDIR
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" $TMPDIR/rp.bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  rm -rf $HOME/.local/state/homeros
  if ! make -s san-objs >$TMPDIR/rp.build 2>&1; then r="caught(build)"
  else
    case $target in
      test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;");;
      flows*) make -s build/san/homeros >/dev/null 2>&1; cmd="make -s $target";;
    esac
    if timeout 900 bash -c "$cmd" >$TMPDIR/rp.run 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  fi
  echo "$r	$name" >> "$3"
  cp -p $TMPDIR/rp.bak "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
