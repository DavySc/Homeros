#!/bin/bash
# run.sh TREE PROBE.c RV...   (objects must be built: make san-objs)
D=$(cd "$(dirname "$0")" && pwd)
cd "$1" && python3 "$D/mk.py" . "$D/$2" && export PATH=/usr/bin:/bin:$PATH && make -s -f Makefile -f "$D/x.mk" rvbin || exit 1
shift 2
export HOME=/tmp/home.rv TMPDIR=/tmp/tmp.rv; mkdir -p $HOME $TMPDIR
for r in "$@"; do echo "#### $r"; RV=$r ./build/san/test_rv 2>&1; done
rm -f tests/test_rv.c
