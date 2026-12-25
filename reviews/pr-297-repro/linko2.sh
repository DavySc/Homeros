#!/bin/bash
# linko2.sh WORKTREE SRC OUT: SRC built with the whole editor at -O2, as `make compilers` builds it with gcc
. /tmp/rv/env.sh
cd "$1" || exit 1
cmd=$(make -n compilers 2>&1 | grep -m1 "^gcc .*-o build/gcc/homeros ")
cmd=${cmd//-o build\/gcc\/homeros /-o $3 }
cmd=${cmd//src\/main.c/$2}
eval "$cmd"
