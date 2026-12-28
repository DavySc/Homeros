#!/usr/bin/env bash
# rp.sh TREE LIST OUT: each line of LIST (planted.sh's format) is applied in TREE, its target run, the file put back
tree=$1 list=$2 out=$3
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
cd "$tree" || exit 1
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp -p "$file" /tmp/rv/keep.$$
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply (%d): %r' % (s.count(old), old))
open(p, 'w').write(s.replace(old, new))
PY
  then echo "NOAPPLY  $name" >>"$out"; continue; fi
  log=/tmp/rv/log.$$.$(date +%s%N)
  if timeout 1500 make -s $target </dev/null >$log 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  why=$(grep -E "WRONG|FAIL|failed|rror" $log | head -2 | cut -c1-160 | tr '\n' '|')
  echo "$r  $name  [$why]" >>"$out"
  cp -p /tmp/rv/keep.$$ "$file"; touch "$file"
done <"$list"
echo "END" >>"$out"
