#!/bin/bash
# the whole check in parts, resumable: one "ok <target>" line per passed target
cd /home/claude/pr; . /home/claude/env.sh
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
for t in compilers test flows dupes unused stack trace conform undo-diff org-conform mcdc "fuzz FUZZ_SECONDS=60" lean frama specs tsan debug-dirs win; do
  n=${t%% *}
  grep -qx "ok $n" /home/claude/chk.ok 2>/dev/null && continue
  if make -s $t > /home/claude/chk-$n.log 2>&1; then echo "ok $n" >> /home/claude/chk.ok; else echo "FAIL $n" >> /home/claude/chk.ok; fi
done
echo finished >> /home/claude/chk.ok
