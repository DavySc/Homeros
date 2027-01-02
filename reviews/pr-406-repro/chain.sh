. /tmp/rv/env.sh
cd /home/claude/Homeros
touch /tmp/rv/chain.out
for t in compilers dupes unused trace stack conform commands tsan debug-dirs fuzz org-conform undo-diff lean frama specs follow cost mcdc test flows win; do
  grep -q "^ok $t$" /tmp/rv/chain.out && continue
  a=$(date +%s)
  if [ $t = flows ]; then fl=$(ls tests/flow_*.txt | grep -v "flow_cs" | tr '\n' ' '); make -s flows FLOWS="$fl" > /tmp/rv/chain.$t.log 2>&1; r=$?
  elif [ $t = fuzz ]; then make -s fuzz FUZZ_SECONDS=60 > /tmp/rv/chain.$t.log 2>&1; r=$?
  else make -s $t > /tmp/rv/chain.$t.log 2>&1; r=$?; fi
  if [ $r = 0 ]; then echo "ok $t" >> /tmp/rv/chain.out; else echo "FAIL $t" >> /tmp/rv/chain.out; fi
  echo "  ($t took $(( $(date +%s) - a )) s)" >> /tmp/rv/chain.out
done
echo END >> /tmp/rv/chain.out
