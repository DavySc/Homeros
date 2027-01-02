#!/bin/bash
# night.sh NAME: what the nightly's proofs step does, on the tree as it stands; then the tree is put back
cd "$(git rev-parse --show-toplevel)"; export PATH=$ELAN/bin:$PATH
log=/tmp/night-$1.log
{
git diff --stat -- include src
(cd design/proofs/c && python3 export.py $FRONT && python3 renumber.py) || { echo "EXPORT-FAILED"; }
echo "--- trees changed:"; git diff --stat design/proofs/c/c | cat
echo "--- lean changed:"; git diff --stat design/proofs/c/HomerosProof | tail -1
s=$(date +%s)
if make proofs 2>&1 | grep -vE "^(✔|info:|ℹ)" ; [ ${PIPESTATUS[0]} = 0 ]; then echo "RESULT $1 GREEN $(( $(date +%s)-s ))s"; else echo "RESULT $1 RED $(( $(date +%s)-s ))s"; fi
} >$log 2>&1
git checkout -q -- design/proofs/c include src
grep -E "^RESULT|as an identifier|^error|EXPORT-FAILED" $log | cut -c1-260 | head -12
