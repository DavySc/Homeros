#!/bin/bash
# usage: rp.sh TREE LIST OUT ; one line per plant in OUT; resumable.  test, flows, fuzz and dupes plants
. /tmp/env.sh
cd "$1" || exit 1
lane=$(basename "$1")
export HOME=/tmp/lane-$lane/home TMPDIR=/tmp/lane-$lane/tmp
mkdir -p $HOME $TMPDIR
git config --global user.email t@t 2>/dev/null; git config --global user.name t 2>/dev/null; git config --global init.defaultBranch main 2>/dev/null
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  case $name in \#*) continue;; esac
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" /tmp/rp.bak.$lane
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  s=$(date +%s)
  if [ "$target" != "win WIN=git" ] && ! make -s san-objs >/tmp/rp.build.$lane 2>&1; then r="caught(build)"
  else
    case $target in
      test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;");;
      flows*) make -s build/san/homeros >/dev/null 2>&1; cmd="make -s $target";;
      win\ WIN=git) cmd="bash src/git/check.sh";;
      *) cmd="make -s $target";;
    esac
    eval "$prep"
    timeout 1500 bash -c "$cmd" >/tmp/rp.run.$lane 2>&1; st=$?
    if [ $st = 0 ]; then r="NOT CAUGHT"; elif [ $st = 124 ]; then r="HANGS"; else r="caught: $(grep -m1 -a -E 'FAIL|fail|differ|Error|error' /tmp/rp.run.$lane | cut -c1-110)"; fi
  fi
  echo "$r	$name	$(( $(date +%s) - s ))s" >> "$3"
  cp -p /tmp/rp.bak.$lane "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
