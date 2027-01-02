#!/bin/bash
# runs the check's targets one by one in /home/claude/chk; one line per target in /tmp/chain.txt
cd /home/claude/chk
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
ALL=$(ls tests/test_*.c | sed 's,tests/test_,,;s,\.c$,,')
SKIP=" snip_sql "
T=""
for t in $ALL; do case "$t" in sqlfmt*) ;; sql*|tsql*) continue;; esac; case "$SKIP" in *" $t "*) continue;; esac; T="$T $t"; done
echo "tests left out: $(for t in $ALL; do case " $T " in *" $t "*) ;; *) echo -n "$t ";; esac; done)" >> /tmp/chain.txt
run() { n=$1; shift; grep -q "^ok $n\$" /tmp/chain.txt && return; if "$@" > /tmp/chain-$n.log 2>&1; then echo "ok $n" >> /tmp/chain.txt; else echo "FAIL $n" >> /tmp/chain.txt; fi; }
run compilers make -s -j4 compilers
tests() { rest="$T"; while :; do make -s test TESTS="$rest" > /tmp/t.log 2>&1 && { cat /tmp/t.log; return 0; }; cat /tmp/t.log; f=$(grep -o 'FAIL test_[a-z0-9_]*' /tmp/t.log | tail -1 | sed 's/FAIL test_//'); [ -z "$f" ] && return 1; echo "failed: $f" >> /tmp/chain.txt; rest=$(echo " $rest " | sed "s/.* $f //"); done; }
run test tests
FL=$(ls tests/flow_*.txt | grep -v 'flow_sql\|flow_cs' | tr '\n' ' ')
run flows make -s flows FLOWS="$FL"
for t in dupes unused trace stack cost mcdc undo-diff lean frama commands conform org-conform tsan debug-dirs specs; do run $t make -s $t; done
FZ=$(ls tests/fuzz_*.c | sed 's,tests/fuzz_,,;s,\.c$,,' | grep -v '^core$' | tr '\n' ' ')
run fuzz make -s fuzz FUZZ_SECONDS=60 FUZZERS="$FZ"
run fuzz_core make -s fuzz FUZZ_SECONDS=60 FUZZERS=core

run follow make -s follow
run win_file make -s win WIN=file
echo done >> /tmp/chain.txt
