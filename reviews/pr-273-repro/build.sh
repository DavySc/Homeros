#!/bin/bash
# build.sh SRC OUT [objdir]: a reviewer's test linked as the Makefile links tests
cd /home/claude/Homeros && . /tmp/env.sh   # PATH with tools-env/bin, SQL_SA_PASSWORD, SQL_PG_PASSWORD
sed -n "1,/^int main(void)/p" tests/test_sql_explore.c | sed "\$d" > /home/claude/rv/head.inc
[ -s /tmp/link.txt ] || make -n test TESTS=XX 2>/dev/null | grep "for t in XX" | sed "s/^for t in XX; do *//; s/ || exit 1;.*//; s/\\\$t/\$T/g; s#tests/test_\$T.c#\$SRC#; s#-o build/san/test_\$T#-o \$OUT#" > /tmp/link.txt
T=x SRC="-I/home/claude/rv -Itests -Wno-unused-function $1" OUT=$2
eval "$(cat /tmp/link.txt)"
