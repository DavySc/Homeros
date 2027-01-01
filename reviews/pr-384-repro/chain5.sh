#!/bin/bash
cd /home/claude/chk
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
. /tmp/sqlenv
O=/tmp/chain5.txt
run() { n=$1; shift; grep -q "^ok $n\$" $O 2>/dev/null && return; if "$@" > /tmp/chain5-$n.log 2>&1; then echo "ok $n" >> $O; else echo "FAIL $n" >> $O; fi; }
run compilers make -s -j4 compilers
run test make -s test
FL=$(ls tests/flow_*.txt | grep -v 'flow_cs' | tr '\n' ' ')
run flows make -s flows FLOWS="$FL"
for t in dupes unused trace stack cost mcdc; do run $t make -s $t; done
run fuzz make -s fuzz FUZZ_SECONDS=60 FUZZERS="core"
echo done >> $O
