#!/bin/sh
# cmp.sh RECORDING: replays a recording of rec.lua or cases.lua (T/K/R lines,
# the whole buffer joined by $ when cases.lua wrote it) through
# tests/test_bqn_keys.c's loop, listing every difference instead of stopping
# at the first.  Run in a tree where `make test TESTS=bqn_keys` has built.
# Record with:  BQN=<mlochbaum/BQN checkout> KEYS='a \ <C-t> ...' SEED=1 CASES=5000 LEN=8 \
#                 nvim --headless --clean -l reviews/pr-251-repro/rec.lua > out.txt
#          or:  BQN=... CASEFILE=reviews/pr-251-repro/cases1.txt nvim --headless --clean -l reviews/pr-251-repro/cases.lua > out.txt
set -e
D=$(cd "$(dirname "$0")" && pwd)
make -s -n test TESTS=bqn_keys | grep -m1 'for t in bqn_keys' | sed "s#^for t in bqn_keys; do ##; s#-o build/san/test_\$t tests/test_\$t.c#-Itests -o build/san/rv_cmp $D/cmp.c#; s# || exit 1;.*##" | sh
XDG_STATE_HOME=$(mktemp -d) ./build/san/rv_cmp "$1"
