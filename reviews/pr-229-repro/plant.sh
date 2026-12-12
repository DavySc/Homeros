#!/bin/bash
# plant.sh NAME OLD NEW: one bug in src/sql/pg.c of the tree in $PWD, test_sql built alone and run
python3 - "$2" "$3" <<'PY' || exit 2
import sys
s = open('src/sql/pg.c').read()
if s.count(sys.argv[1]) != 1: sys.exit('plant does not apply')
open('src/sql/pg.c', 'w').write(s.replace(sys.argv[1], sys.argv[2]))
PY
gcc -std=gnu17 -D_GNU_SOURCE -w -O1 -g -fsanitize=address,undefined -Iinclude -o /tmp/test_sql_plant tests/test_sql.c src/sql/{net,pg,tds,db}.c src/uni/*.c src/str/*.c src/tools/match.c src/date/*.c src/loop/*.c -lssl -lcrypto || { git checkout src/sql/pg.c; echo "BUILD BROKEN $1"; exit 2; }
out=$(/tmp/test_sql_plant 2>&1); rc=$?
git checkout -q src/sql/pg.c
if [ $rc = 0 ]; then echo "NOT CAUGHT  $1"; else echo "caught      $1: $(echo "$out" | grep -m1 'CHECK(' | cut -c1-110)"; fi
