export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
cd /home/claude/Homeros
touch /tmp/rv/chain.out
for t in conform commands dupes unused trace test compilers flows tsan debug-dirs fuzz org-conform undo-diff lean frama specs follow stack cost mcdc win; do
  grep -q "^ok $t$" /tmp/rv/chain.out && continue
  a=$(date +%s)
  if make -s $t > /tmp/rv/chain.$t.log 2>&1; then echo "ok $t" >> /tmp/rv/chain.out; else echo "FAIL $t" >> /tmp/rv/chain.out; fi
  echo "  ($t took $(( $(date +%s) - a )) s)" >> /tmp/rv/chain.out
done
echo END >> /tmp/rv/chain.out
