#!/bin/bash
# cmp.sh KEYS: Neovim, the PR head (probe), main (base)
echo "== $1"; /tmp/st/nv.sh "$1" | sed 's/.*nvim:/nvim:/'
for d in probe base; do s=$(mktemp -d); cp ${TEXT:-/tmp/st/text} $s/text; printf "%-5s " $d; XDG_STATE_HOME=$s/state TEXT=$s/text KEYS="$1" /home/claude/$d/build/san/test_zstate 2>&1 | tail -1; rm -rf $s; done
