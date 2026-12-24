#!/usr/bin/env bash
# from the repository's root: the two drivers of reviews/pr-288.md into build/
set -e
for p in drive split; do
	gcc -std=c17 -D_DEFAULT_SOURCE -g -fsanitize=address,undefined -Iinclude -o build/rv288-$p reviews/pr-288-repro/$p.c \
		src/sql/db2.c src/sql/net.c src/str/*.c src/uni/*.c src/date/*.c src/tools/match.c src/loop/*.c -lssl -lcrypto
done
