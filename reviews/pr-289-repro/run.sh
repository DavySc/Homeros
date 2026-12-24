#!/bin/bash
# from the repository's root: the three programs of findings 1 to 3, under
# the sanitizers (each reports a fault) and as the editor is built (1 aborts,
# 3 ends in a segmentation fault, 2 reads past the buffer and says nothing)
cd "$(dirname "$0")/../.."
S="src/sql/ora.c src/sql/net.c src/sql/run.c src/tools/match.c src/syntax/tsql*.c src/str/*.c src/uni/*.c src/date/*.c src/text/*.c reviews/pr-289-repro/clock.c"
mkdir -p build/pr289
for p in poc1 poc2 poc3; do
	clang -g -O1 -fsanitize=address,undefined -D_DEFAULT_SOURCE -std=c17 -Iinclude -o build/pr289/$p reviews/pr-289-repro/$p.c $S -lssl -lcrypto || exit 1
	gcc -O2 -D_DEFAULT_SOURCE -std=c17 -Iinclude -o build/pr289/$p.plain reviews/pr-289-repro/$p.c $S -lssl -lcrypto || exit 1
	echo "== $p, sanitizers"; ASAN_OPTIONS=detect_leaks=0 build/pr289/$p 2>&1 | grep -m3 "ERROR\|runtime error\|ora_parse"
	echo "== $p, gcc -O2"; build/pr289/$p.plain; echo "exit $?"
done
