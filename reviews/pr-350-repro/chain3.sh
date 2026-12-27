#!/bin/bash
# second pass, after chain2: the targets it left out, one "ok" line each
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
. /home/claude/rv/env.sh
cd /home/claude/Homeros || exit 1
out=/tmp/chain3.out
while pgrep -f chain2.sh > /dev/null; do sleep 10; done
for t in conform org-conform undo-diff lean frama mcdc tsan; do
	grep -qxF "ok $t" $out 2>/dev/null && continue
	if make -s $t </dev/null > /tmp/chain3.log 2>&1; then echo "ok $t" >> $out
	else echo "FAIL $t: $(tail -4 /tmp/chain3.log | tr '\n' ' ' | cut -c1-500)" >> $out; cp /tmp/chain3.log /tmp/chain3.fail.$t; fi
done
echo done >> $out
