#!/bin/bash
# how long the other files' programs run on after check.sh has returned with a failure
cd /home/claude/exp
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:/nix/var/nix/profiles/default/bin:$PATH
pat='oracle_conv.py|oracle_rdi.py|oracle_msf.sh|oracle_x64.py|debug-check/.*/(pdb2rdi|rdiq|msfq|x64q)'
for v in "STEP=oracle PLANT_CONV=recur_clang.pdb" "STEP=oracle PLANT_RDI=blocks_o2.rdi" "STEP=x64 PLANT_X64=threads_o2.exe"; do
  s=$(date +%s); env $v bash src/debug/check.sh > /tmp/or.out 2>&1; rc=$?; t=$(( $(date +%s) - s ))
  n0=$(pgrep -fc -- "$pat"); max=$n0; s2=$(date +%s)
  while [ "$(pgrep -fc -- "$pat")" -gt 0 ]; do sleep 1; n=$(pgrep -fc -- "$pat"); [ "$n" -gt "$max" ] && max=$n; [ $(( $(date +%s) - s2 )) -gt 900 ] && break; done
  echo "$v: check.sh rc=$rc after $t s; $n0 of its processes still running then, the last gone $(( $(date +%s) - s2 )) s later"
done
