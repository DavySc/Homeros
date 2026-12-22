#!/bin/bash
# t.sh DIR: build san objects in DIR and run test_sql_explore alone
cd "$1" || exit 2
. /tmp/env.sh
make -s build/san/homeros >/dev/null 2>&1 || { echo BUILDFAIL; exit 3; }
eval "$(make -s -p -n 2>/dev/null | awk '/^(WARN|CPPFLAGS|SAN|LIBS|OBJS) :?=/' | head -0)"
v() { make -s --no-print-directory -f Makefile -f - print-$1 <<<"print-%: ; @echo \$(\$*)"; }
gcc $(v WARN) $(v CPPFLAGS) $(v SAN) -o build/san/test_sql_explore tests/test_sql_explore.c $(make -s --no-print-directory -f Makefile -f - pr <<<'pr: ; @echo $(call o,san,$(SRCS))') $(v OBJS) $(v LIBS) || { echo LINKFAIL; exit 4; }
timeout 300 ./build/san/test_sql_explore
