#!/bin/bash
# check2.sh TARGET...: each make target of the check on the stand-in tree (PR 258's head merged with PR 259's), its log and time kept; a target already ok is skipped
. /home/claude/env2.sh
cd /home/claude/rv2/stand || exit 1
for t in "$@"; do
  [ -f /home/claude/rv2/check/$t.ok ] && continue
  s=$(date +%s)
  if make $t >/home/claude/rv2/check/$t.log 2>&1; then echo "$t ok $(( $(date +%s) - s ))s" | tee /home/claude/rv2/check/$t.ok; else echo "$t FAIL $(( $(date +%s) - s ))s" | tee /home/claude/rv2/check/$t.fail; fi
done
echo BATCH_DONE
