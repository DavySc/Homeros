#!/bin/sh
# p.sh 'initial' 'keys' ...: each key string typed into /tmp/rv.lean
P=${P:-build/san/rv_probe}; I=$1; shift
for k; do printf '%-30s ' "$k"; $P ${F:-/tmp/rv.lean} "$I" "$k" 2>&1 | tail -n1; done
