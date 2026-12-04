#!/bin/bash
# mk.sh TREE [SA=1]: builds TREE/build/san/test_p207 from p207.c with the tree's own test line.
# SA=1: on a scratch copy of sql.c, the host's line is an sa login with trust (to reach the picker off Windows).
set -e
T=$1; H=$(cd "$(dirname "$0")" && pwd); cd $T
cp $H/p207.c tests/test_p207.c
if [ "$2" = SA=1 ]; then
  cp src/sql/sql.c /tmp/rv/sql.c.orig
  python3 - <<PY
s=open('src/sql/sql.c').read(); a='"%.*s mssql %.*s - -"'; assert s.count(a)==1
open('src/sql/sql.c','w').write(s.replace(a,'"%.*s mssql %.*s sa - $TRUST pass=Homeros_Test1"'))
PY
fi
make -s san-objs
L=$(make -n test TESTS=p207 | grep -m1 '^for t in p207' | sed 's/^for t in p207; do //; s/ || exit 1; .*$//'); t=p207
eval "$L"
rm tests/test_p207.c
if [ "$2" = SA=1 ]; then cp /tmp/rv/sql.c.orig src/sql/sql.c; mv build/san/test_p207 build/san/test_p207sa$TRUST; rm -f build/san/o/src/sql/sql.o; make -s san-objs; fi
