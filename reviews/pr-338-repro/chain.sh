#!/bin/bash
cd /home/claude/Homeros
export PATH=/usr/bin:/bin:$PWD/tools-env/bin:$PATH
for t in dupes unused trace stack cost test "flows FLOWS='tests/flow_edit.txt tests/flow_git.txt tests/flow_zig.txt tests/flow_complete.txt tests/flow_project.txt tests/flow_odin.txt tests/flow_org.txt tests/flow_lean.txt tests/flow_lean_restart.txt'" mcdc undo-diff commands conform org-conform lean frama specs tsan debug-dirs "fuzz FUZZ_SECONDS=60"; do
  n=$(echo $t | cut -d' ' -f1)
  grep -q "^ok $n$" /tmp/rv/chain.res 2>/dev/null && continue
  if eval make -s $t >/tmp/rv/chain-$n.log 2>&1; then echo "ok $n" >>/tmp/rv/chain.res; else echo "FAIL $n" >>/tmp/rv/chain.res; fi
done
echo END >>/tmp/rv/chain.res
