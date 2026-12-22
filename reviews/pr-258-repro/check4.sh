#!/bin/bash
# check4.sh TARGET...: each make target on the stand-in tree (PR 258's head dd3e825f merged with PR 259's f83afcc3, tree 901bdf82), its log and time kept (check3.sh, the fourth pass's directory)
. /home/claude/env2.sh
cd /home/claude/rv2/stand || exit 1
C=/home/claude/rv4
for t in "$@"; do
  s=$(date +%s)
  if make $t >$C/stand-$t.log 2>&1; then echo "$t ok $(( $(date +%s) - s ))s"; else echo "$t FAIL $(( $(date +%s) - s ))s"; fi
done
echo BATCH_DONE
