#!/bin/bash
# run.sh PLANTS: each plant in the built copy t/: patch, rebuild objects, relink its test, run; restore
cd /tmp/rv/pl/t; export PATH=/home/claude/pr205/tools-env/bin:$PATH XDG_STATE_HOME=$PWD/build/state
L=$(sed 's#/home/claude/pr213#/tmp/rv/pl/t#g' /tmp/rv/link213.txt)
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  t=${target#test TESTS=}
  cp "$file" /tmp/rv/pl/saved
  python3 - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if ! make -s san-objs > /tmp/rv/pl/build.log 2>&1; then r="NOBUILD(gcc)"
  elif ! clang -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude $(make -s -n compilers 2>/dev/null | grep -o -- '-I[^ ]*\|-D[A-Z_]*' | sort -u | tr '\n' ' ') -fsyntax-only "$file" > /tmp/rv/pl/clang.log 2>&1; then r="NOBUILD(clang)"
  else cmd=${L//\$t/$t}; eval "$cmd" > /tmp/rv/pl/link.log 2>&1; rm -rf build/state
    if timeout 900 build/san/test_$t > /tmp/rv/pl/out.log 2>&1; then r=MISSED; else r="caught: $(grep -m1 -a "CHECK\|differ\|ERROR\|case" /tmp/rv/pl/out.log | cut -c1-90)"; fi
  fi
  echo "$r | $name"
  cp /tmp/rv/pl/saved "$file"
done < "$1"
echo PLANTSDONE
