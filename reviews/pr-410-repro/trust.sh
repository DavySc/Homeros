#!/bin/bash
# usage: trust.sh TREE [CONTAINER]: does a PostgreSQL login keep the password?  Builds
# tests/test_sql.c's driver with one line more (it prints whether Pg.pass still holds
# text once the batch is done) and runs "select 1" on 127.0.0.1:5432, inside CONTAINER's
# network when given (the postgres image trusts 127.0.0.1 there: no password asked).
# Needs SQL_PG_PASSWORD (any text does for a server that asks for none).
cd "$1" || exit 1
sed 's|^\tif (pass) db_close(&d);|\tif (pass \&\& pg == DB_PG) fprintf(stderr, "password kept: %s\\n", d.g.pass[0] ? "YES" : "no");\n&|' tests/test_sql.c > tests/test_trust.c
grep -q "password kept" tests/test_trust.c || exit 2
make -s san-objs >/dev/null 2>&1 || exit 3
t=trust; eval "$(make -n test TESTS=trust 2>/dev/null | grep '^for t in trust;' | sed 's/^for t in trust; do //; s/ || exit 1; .*//')" || exit 4
NS=; [ -n "$2" ] && NS="nsenter -t $(docker inspect -f '{{.State.Pid}}' $2) -n"
echo "select 1" | $NS ./build/san/test_trust run -p -t
rm -f tests/test_trust.c build/san/test_trust
