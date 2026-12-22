#!/bin/bash
# fast.sh PLANTFILE PATTERN : runs test_sql_explore under each matching plant in /home/claude/pl
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1
cd /home/claude/pl
grep -n "$2" "$1" | grep "TESTS=sql_explore" | while IFS= read -r nl; do
  n=${nl%%:*}; l=${nl#*:}
  git checkout -q -- src tests
  python3 -I /home/claude/rv/plant.py "$l" || { echo "$n NOAPPLY"; continue; }
  if ! { make -s build/san/o/src/sql/sql.o && bash /home/claude/rv/link.sh; } >/tmp/pb.log 2>&1; then echo "$n CAUGHT(build)"; continue; fi
  if timeout 300 build/san/test_sql_explore >/tmp/pr.log 2>&1; then echo "$n MISSED ${l%%~*}"; else echo "$n caught"; fi
done
git checkout -q -- src tests
make -s build/san/o/src/sql/sql.o && bash /home/claude/rv/link.sh
