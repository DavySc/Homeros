#!/bin/sh
# usage: sh reviews/pr-267-repro/onthread.sh [rounds] [seed]
o=${TMPDIR:-/tmp}/pr267; mkdir -p $o
gcc -std=c17 -D_DEFAULT_SOURCE -Dmain=test_main -Itests -Iinclude -Isrc/debug/engine -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -c -o $o/t.o tests/test_debug_target.c || exit 2
gcc -std=c17 -D_DEFAULT_SOURCE -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -pthread -o $o/onthread reviews/pr-267-repro/onthread.c $o/t.o src/debug/engine/target.c || exit 2
$o/onthread "$@"
