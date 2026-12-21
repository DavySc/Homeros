#!/usr/bin/env bash
# CASE=A|B|C bash reviews/pr-243-repro/front.sh   (from the repository's top)
# makes tests/test_zz243.c from test_debug_front.c's head and front_main.c, runs it
# as one test (PR 222's one.mk), removes it
n=$(grep -n '^int main' tests/test_debug_front.c | cut -d: -f1)
{ head -n $((n - 1)) tests/test_debug_front.c; cat reviews/pr-243-repro/front_main.c; } > tests/test_zz243.c
make -s -f Makefile -f reviews/pr-222-repro/one.mk one T=zz243 2>&1 | grep -v "^ *#[0-9]* .*\(loop_once\|libc\)" | head -${LINES_SHOWN:-40}
rm -f tests/test_zz243.c
