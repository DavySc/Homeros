#!/bin/bash
# the flows from flow_go on, each alone, one line per flow
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
. /home/claude/rv/env.sh
cd /home/claude/Homeros || exit 1
for f in go lean lean_restart lua multicursor odin org project sql sql_compare sql_db2 sql_ora sql_style zig; do
	if make -s flows FLOWS=tests/flow_$f.txt </dev/null > /tmp/flow2.$f.log 2>&1; then echo "ok $f"; else echo "FAIL $f"; fi
done >> /tmp/flows2.out
echo done >> /tmp/flows2.out
