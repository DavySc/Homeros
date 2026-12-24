#!/bin/bash
# build.sh TREE OUT: tests/test_sql.c of TREE with the SQL clients alone,
# under ASan and UBSan (no editor: seconds, not the whole build)
W=$1; D=$(dirname "$0")
clang -g -O1 -fsanitize=address,undefined -D_DEFAULT_SOURCE -std=c17 -Wall -Wextra -Werror -I$W/include -o "$2" $W/tests/test_sql.c $W/src/sql/net.c $W/src/sql/tds.c $W/src/sql/pg.c $W/src/sql/db2.c $W/src/sql/ora.c $W/src/sql/db.c $W/src/sql/run.c $W/src/str/*.c $W/src/uni/*.c $W/src/date/*.c $W/src/tools/match.c $W/src/syntax/tsql*.c $W/src/text/*.c $D/clock.c -lssl -lcrypto
