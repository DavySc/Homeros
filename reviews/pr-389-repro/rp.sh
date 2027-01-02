#!/bin/bash
# usage: rp.sh TREE LIST OUT ; one line per plant in OUT; resumable
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
cd "$1" || exit 1
L=/tmp/lane.$(basename $1); mkdir -p $L/home $L/tmp
export XDG_STATE_HOME=$1/build/state
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name	" "$3" && continue
  cp -p "$file" $L/bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name	" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  rm -rf build/state $L/home/.local $L/tmp/*
  cmd=; r=
  if ! make -s san-objs >$L/build 2>&1; then r="caught(build)"
  else case $target in
      test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;");;
      *) cmd="make -s $target";;
    esac; fi
  if [ -n "$cmd" ]; then if HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp timeout 900 bash -c "$cmd" >$L/run 2>&1; then r="NOT CAUGHT"; else r="caught"; [ $? = 124 ] && r="caught(timeout)"; fi; fi
  echo "$r	$name	[$(grep -m1 -a "FAIL\|CHECK\|Error\|error:" $L/run $L/build 2>/dev/null | head -1 | cut -c1-140)]" >> "$3"
  cp -p $L/bak "$file"; touch "$file"
done < "$2"
make -s san-objs >/dev/null 2>&1
echo "END" >> "$3"
