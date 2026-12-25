#!/bin/bash
# mk.sh TREE probe.c OUT : build a probe that #includes sql.c against TREE's objects
link=$(grep "^for t in" /tmp/mk.txt | sed 's/^for t in sql_editor; do //; s/ || exit 1;.*//; s#build/san/o/src/sql/sql.o##; s#-o build/san/test_\$t tests/test_\$t.c#-Wno-unused-function -Isrc/sql -o '"$3 $2"'#')
cd $1 && eval "$link"
