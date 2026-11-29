#!/bin/bash
S=/tmp/claude-0/-home-claude/ed92e951-e306-5fb4-9b0b-d556bdc7fb0a/scratchpad/w
export PATH=$S/pr/tools-env/bin:$PATH
cd $S/m
rm -rf build/state
for t in $(ls tests/test_*.c | sed 's/tests\/test_//; s/\.c//'); do
  grep -q "^test_$t=0" $S/check.res && continue
  (eval "$(sed "s/\$\$t/$t/g" $S/line.txt)" && ./build/san/test_$t) >$S/t-$t.log 2>&1; echo "test_$t=$?" >>$S/check.res
done
make -s test TESTS=keys_gq >$S/c-testtail.log 2>&1; echo "testtail=$?" >>$S/check.res
for st in dupes undo-diff lean frama conform org-conform fuzz win specs; do make $st >$S/c-$st.log 2>&1; echo "$st=$?" >>$S/check.res; done
echo done >>$S/check.res
