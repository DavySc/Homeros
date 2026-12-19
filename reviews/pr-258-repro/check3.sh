#!/bin/bash
# check3.sh TARGET...: each make target of the check on the stand-in tree (PR 258's head c85e699b merged with PR 259's f83afcc3, tree 9c413a14), its log and time kept; a target already ok is skipped (check2.sh, the third pass's directory)
. /home/claude/env2.sh
cd /home/claude/rv2/stand || exit 1
C=/home/claude/rv3/check
for t in "$@"; do
  [ -f $C/$t.ok ] && continue
  s=$(date +%s)
  if make $t >$C/$t.log 2>&1; then echo "$t ok $(( $(date +%s) - s ))s" | tee $C/$t.ok; else echo "$t FAIL $(( $(date +%s) - s ))s" | tee $C/$t.fail; fi
done
echo BATCH_DONE
