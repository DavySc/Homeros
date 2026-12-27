#!/bin/bash
# usage: rp2.sh TREE LIST OUT ; one line per plant in OUT; resumable (after pr-358-repro/rp.sh)
. /home/claude/env.sh   # the review container's PATH and the test servers' passwords
export PATH=/home/claude/gitbin:$1/tools-env/bin:/usr/bin:/bin:$PATH
cd "$1" || exit 1
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  case $name in \#*) continue;; esac
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" /tmp/rp.bak.$$
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  rm -rf ~/.local/state/homeros/journal/* 2>/dev/null
  case $target in
    fuzz*) cmd="make -s $target";;
    *) if ! make -s san-objs >/tmp/rp.build.$$ 2>&1; then echo "caught(build)	$name" >> "$3"; cp -p /tmp/rp.bak.$$ "$file"; touch "$file"; continue; fi
       case $target in
         test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;");;
         flows*) make -s build/san/homeros >/dev/null 2>&1; cmd="make -s $target";;
         *) cmd="make -s $target";;
       esac;;
  esac
  if timeout 900 bash -c "$cmd" >/tmp/rp.run.$$ 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  echo "$r	$name" >> "$3"
  cp /tmp/rp.run.$$ "$3.last"
  cp -p /tmp/rp.bak.$$ "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
