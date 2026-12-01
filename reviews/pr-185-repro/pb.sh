#!/bin/bash
# usage: pb.sh TREE name  -> builds TREE/build/san/test_name from tests/test_name.c
S=/tmp/claude-0/-home-claude/ed92e951-e306-5fb4-9b0b-d556bdc7fb0a/scratchpad/w
cd $1 && t=$2 && eval "$(sed "s/\$\$t/$2/g" $S/line.txt)"
