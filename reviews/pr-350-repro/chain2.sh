#!/bin/bash
# second pass: the check on the PR's head in /home/claude/Homeros, one "ok" line per passed target
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
. /home/claude/rv/env.sh
cd /home/claude/Homeros || exit 1
out=/tmp/chain2.out
nix build -f tools.nix tools -o tools-env > /tmp/nix2.log 2>&1 || echo "FAIL nix" >> $out
timeout 600 sh -c 'until docker exec ora healthcheck.sh >/dev/null 2>&1; do sleep 2; done'
for t in "-j4 compilers" test dupes unused stack trace commands cost "flows FLOWS=\"$(ls tests/flow_*.txt | grep -v flow_cs | tr '\n' ' ')\"" "fuzz FUZZ_SECONDS=60"; do
	grep -qxF "ok $t" $out 2>/dev/null && continue
	if eval make -s $t </dev/null > /tmp/chain2.log 2>&1; then echo "ok $t" >> $out
	else echo "FAIL $t: $(tail -4 /tmp/chain2.log | tr '\n' ' ' | cut -c1-500)" >> $out; cp /tmp/chain2.log "/tmp/chain2.fail.$(echo $t | cut -c1-8 | tr -d ' -')"; fi
done
echo done >> $out
