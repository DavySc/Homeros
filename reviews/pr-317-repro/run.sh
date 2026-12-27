#!/bin/sh
# run.sh NAME: the flow NAME.txt (after az.pre or gh.pre, by its first line "# az" or "# gh") against host.py
cd "$(dirname "$0")/../.." && pre=$(sed -n '1s/# //p' reviews/pr-317-repro/$1.txt) && cat reviews/pr-317-repro/$pre.pre reviews/pr-317-repro/$1.txt > /tmp/flow-$1.txt && PATH=/usr/bin:/bin:$PATH ./build/san/flow build/san/homeros /tmp/flow-$1.txt
