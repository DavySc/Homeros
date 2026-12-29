#!/bin/bash
# third pass: on dc808d4a, the targets its files can change
cd /home/claude/chk
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
ALL=$(ls tests/test_*.c | sed 's,tests/test_,,;s,\.c$,,')
T=""
for t in $ALL; do case "$t" in sqlfmt*) ;; sql*|tsql*|snip_sql) continue;; esac; T="$T $t"; done
run() { n=$1; shift; if "$@" > /tmp/chain3-$n.log 2>&1; then echo "ok $n" >> /tmp/chain3.txt; else echo "FAIL $n" >> /tmp/chain3.txt; fi; }
for t in compilers dupes unused trace stack; do run $t make -s $t; done
run test make -s test TESTS="$T"
FL=$(ls tests/flow_*.txt | grep -v 'flow_sql\|flow_cs' | tr '\n' ' ')
run flows make -s flows FLOWS="$FL"
for t in cost mcdc conform commands specs; do run $t make -s $t; done
run fuzz make -s fuzz FUZZ_SECONDS=60
echo done >> /tmp/chain3.txt
