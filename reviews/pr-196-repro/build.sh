#!/bin/bash
# build.sh <worktree> <name>: builds /home/claude/rv/<name>.c against the
# worktree's ASan objects, into <worktree>/build/san/<name> (the link line of
# `make test` with the source swapped)
cd $1 && export PATH=/home/claude/Homeros/tools-env/bin:$PATH && make -s san-objs >/dev/null && cmd=$(make -n test TESTS=tools_make | grep '^for t in' | sed 's/^for t in tools_make; do //; s/ || exit 1;.*//') && cmd=${cmd//-o build\/san\/test_\$t tests\/test_\$t.c/-Itests -o build/san/$2 /home/claude/rv/$2.c} && eval "$cmd"
