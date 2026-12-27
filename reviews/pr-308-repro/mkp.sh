#!/bin/bash
# mkp.sh TREE probe.c OUT : link a probe as make links a test
link=$(grep "^for t in" /tmp/mk.txt | sed 's/^for t in sql_editor; do //; s/ || exit 1;.*//; s#-o build/san/test_\$t tests/test_\$t.c#-Itests -o '"$3 $2"'#')
cd $1 && eval "$link"
