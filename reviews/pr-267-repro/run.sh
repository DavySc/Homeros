#!/bin/sh
# usage: sh reviews/pr-267-repro/run.sh [probe...]   from the repository's top
set -u
d=reviews/pr-267-repro o=${TMPDIR:-/tmp}/pr267
mkdir -p $o
cc -O1 -g -pthread -no-pie -o $o/victims $d/victims.c || exit 2
gcc -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -o $o/probe $d/probe.c src/debug/engine/target.c || exit 2
for p in ${@:-leader leader-attach many-exit many-signal fork exec int3 sigstop pipe line steps leader-exec leader-kill vfork-slow wakes}; do
	echo "== $p"; $o/probe $p $o/victims; echo "   exit $?"
done
pkill -9 -f $o/victims 2>/dev/null; true
