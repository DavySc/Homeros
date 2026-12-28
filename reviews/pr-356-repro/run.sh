#!/bin/sh
# run.sh NAME: the flow az.pre + NAME.txt against tests/forgehost.py (needs build/san/homeros and build/san/flow)
cd "$(dirname "$0")/../.." && cat reviews/pr-356-repro/az.pre reviews/pr-356-repro/$1.txt > /tmp/flow-$1.txt && PATH=/usr/bin:/bin:$PATH ./build/san/flow build/san/homeros /tmp/flow-$1.txt
