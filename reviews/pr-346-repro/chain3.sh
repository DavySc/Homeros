#!/bin/bash
# merge-only look at 9217f860, resumable
cd /home/claude/pr346
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
O=/home/claude/r346/chain3.ok
T=$(ls tests/test_keys*.c tests/test_core_contract.c tests/test_core_visual.c tests/test_tty_input.c tests/test_lsp.c tests/test_snip.c tests/test_go*.c tests/test_syntax.c 2>/dev/null | sed 's#tests/test_##;s#\.c##' | tr '\n' ' ')
for t in compilers dupes unused trace "test TESTS=\"$T\"" "conform SEED=3461" "fuzz FUZZERS=\"keys keys_all\" FUZZ_SECONDS=60"; do
  n=$(echo "${t%% *}")
  grep -q "^ok $n\$" $O 2>/dev/null && continue
  if eval make -s $t >/home/claude/r346/chain3-$n.log 2>&1; then echo "ok $n" >>$O; else echo "FAIL $n" >>$O; fi
done
echo CHAIN-END >>$O
