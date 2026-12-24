#!/usr/bin/env bash
# bash reviews/pr-244-repro/front.sh [front2_main.c]   (PLACES=n, TEXTS=n in the environment: front_main.c)   (from the repository's top)
# makes tests/test_zz244.c from test_debug_front.c's head and front_main.c, runs it
# as one test (PR 222's one.mk), removes it
n=$(grep -n '^int main' tests/test_debug_front.c | cut -d: -f1)
{ head -n $((n - 1)) tests/test_debug_front.c; cat reviews/pr-244-repro/${1:-front_main.c}; } > tests/test_zz244.c
make -s -f Makefile -f reviews/pr-222-repro/one.mk one T=zz244 2>&1 | tail -30
rm -f tests/test_zz244.c
