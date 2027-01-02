#!/bin/bash
cd /home/claude/chk
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
O=/tmp/chain3.txt
ALL=$(ls tests/test_*.c | sed 's,tests/test_,,;s,\.c$,,')
T=""
for t in $ALL; do case "$t" in sqlfmt*) ;; sql*|tsql*|snip_sql) continue;; esac; T="$T $t"; done
run() { n=$1; shift; grep -q "^ok $n\$" $O 2>/dev/null && return; if "$@" > /tmp/chain3-$n.log 2>&1; then echo "ok $n" >> $O; else echo "FAIL $n" >> $O; fi; }
run compilers make -s -j4 compilers
run test make -s test TESTS="$T"
FL=$(ls tests/flow_*.txt | grep -v 'flow_sql\|flow_cs' | tr '\n' ' ')
run flows make -s flows FLOWS="$FL"
for t in dupes unused trace stack cost mcdc; do run $t make -s $t; done
run fuzz make -s fuzz FUZZ_SECONDS=60 FUZZERS="core git"
echo done >> $O
