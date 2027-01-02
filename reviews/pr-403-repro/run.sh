#!/bin/bash
# usage: run.sh TREE FLOW...   runs each flow script with TREE's sanitizer editor
tree=$1; shift
export PATH=/usr/bin:/bin:$PATH
cd "$tree" || exit 1
for f in "$@"; do
	timeout 200 ./build/san/flow build/san/homeros "$f" 2>&1 | tail -45
	echo "== $f exit ${PIPESTATUS[0]}"
done
