#!/bin/bash
# the new head f6dfca5b: every target its changes can reach (specs, lean, frama, undo-diff, org-conform passed on 9146b8c8 and read no changed file)
export PATH=/home/claude/tools-env/bin:$PATH
cd /home/claude/chk
T=$(ls tests/test_*.c | sed 's|tests/test_||; s|\.c$||' | grep -v -E '^(sql|snip_sql)' | tr '\n' ' ')
F=$(ls tests/flow_*.txt | grep -v flow_sql | tr '\n' ' ')
run() { n=$1; shift; s=$(date +%s); "$@" >/tmp/chk3-$n.log 2>&1; echo "$n exit $? $(( $(date +%s) - s )) s" >> /tmp/chk3.summary; }
run compilers make compilers
run test-without-sql make test TESTS="$T"
run flows-without-sql make flows FLOWS="$F"
for t in tsan debug-dirs win dupes unused stack mcdc trace conform; do run $t make $t; done
run fuzz make fuzz
echo done >> /tmp/chk3.summary
