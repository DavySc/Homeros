#!/bin/bash
# usage: plant.sh PLANTS.txt  (lines as tests/plants/*.txt) in the built copy $S/p:
# the file patched, its sanitizer object rebuilt by make, clang -fsyntax-only -Werror,
# the test linked and run, the file put back.
S=/tmp/claude-0/-home-claude/ed92e951-e306-5fb4-9b0b-d556bdc7fb0a/scratchpad/w
export PATH=$S/pr/tools-env/bin:$PATH
cd $S/p
CF=$(sed 's/^gcc //; s/ -O1 -g -fsanitize.*//' $S/line.txt)
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue; t=${target#test TESTS=}
  cp $file $S/keep.c
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN (does not apply once)  $name"; continue; }
import sys
old, new = sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(sys.argv[1]).read()
if s.count(old) != 1: sys.exit(1)
open(sys.argv[1], 'w').write(s.replace(old, new))
PY
  if ! clang $CF -I$(dirname $file) -fsyntax-only $file 2>$S/pl-clang.log; then echo "BROKEN (clang: $(grep -m1 error $S/pl-clang.log))  $name"
  elif ! make -s san-objs >$S/pl-make.log 2>&1; then echo "BROKEN (gcc: $(grep -m1 error $S/pl-make.log))  $name"
  elif ! eval "$(sed "s/\$\$t/$t/g" $S/line.txt)" 2>$S/pl-link.log; then echo "BROKEN (link)  $name"
  elif timeout 900 ./build/san/test_$t >$S/pl-out.log 2>&1; then echo "NOT CAUGHT  $name"
  else echo "CAUGHT  $name  [$(grep -v '^$' $S/pl-out.log | grep -m1 'CHECK\|differ\|ERROR' | cut -c1-110)]"; fi
  cp $S/keep.c $file
done < $1
make -s san-objs >/dev/null 2>&1
