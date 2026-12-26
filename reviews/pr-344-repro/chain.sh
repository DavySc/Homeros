#!/bin/bash
# the check in parts, resumable: one "ok <target>" line per passed target
cd /home/claude/pr344
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
for t in compilers test dupes unused trace stack cost mcdc commands "conform SEED=34401" lean frama "fuzz FUZZ_SECONDS=60" specs tsan debug-dirs; do
  grep -qx "ok $t" /home/claude/r344/chain.ok 2>/dev/null && continue
  if make -s $t >/home/claude/r344/chain-${t%% *}.log 2>&1; then echo "ok $t" >>/home/claude/r344/chain.ok; else echo "FAIL $t" >>/home/claude/r344/chain.ok; fi
done
echo CHAIN-END >>/home/claude/r344/chain.ok
