#!/bin/bash
# plants.sh <worktree> <tag> [plants file]: each racket plant in place: apply, build test_racket, run (limit 900 s), restore
S=$(dirname "$0"); wt=$1; tag=$2; pf=${3:-$wt/tests/plants/racket.txt}; n=0
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue; n=$((n+1))
  cd $wt; git checkout -q -- src tests/test_racket.c 2>/dev/null
  python3 - "$wt/$file" "$old" "$new" <<'PY' || { echo "$tag $n BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
  b=$($S/bt.sh $wt 2>&1 | grep -m1 'error')
  [ -n "$b" ] && { echo "$tag $n BUILD-ERROR $name: $b"; continue; }
  s=$(date +%s.%N); timeout 900 ./build/san/test_racket >$S/out/$tag.p$n.out 2>$S/out/$tag.p$n.err </dev/null; rc=$?; e=$(date +%s.%N)
  printf '%s %d rc=%d %.1fs | %s | %s\n' $tag $n $rc $(echo "$e - $s" | bc) "$(grep -a -m1 -o 'test_racket.c:[0-9]*: CHECK.*\|ERROR: .*Sanitizer.*\|runtime error.*' $S/out/$tag.p$n.err | cut -c1-110)" "${name:0:70}"
done < <(grep -v -e '^#' -e '^$' $pf)
cd $wt; git checkout -q -- src tests/test_racket.c; $S/bt.sh $wt >/dev/null 2>&1; echo "$tag restored: $(git status --short | wc -l) changed files"
