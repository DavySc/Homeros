#!/bin/bash
# the check's targets one by one, resumable: one "ok" line per passed target
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
export HOMEROS_DBGSHIM=/home/claude/Homeros/tools-env/lib/libdbgshim.so
. /tmp/sqlenv
cd /home/claude/Homeros || exit 1
for t in "$@"; do
  grep -qx "ok $t" /tmp/rv/chain.out 2>/dev/null && continue
  s=$(date +%s)
  if make -s $t > "/tmp/rv/chain_${t// /_}.log" 2>&1; then echo "ok $t" >> /tmp/rv/chain.out; echo "  ($t: $(( $(date +%s) - s )) s)" >> /tmp/rv/chain.out
  else echo "FAIL $t" >> /tmp/rv/chain.out; fi
done
echo "END $*" >> /tmp/rv/chain.out
