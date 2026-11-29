#!/bin/bash
# usage: pm.sh name -> $S/bin/name from $S/repro/test_name.c against the merged tree's sanitizer objects
S=/tmp/claude-0/-home-claude/ed92e951-e306-5fb4-9b0b-d556bdc7fb0a/scratchpad/w
cd $S/m && mkdir -p $S/bin && eval "$(sed "s#tests/test_\$t.c#$S/repro/test_$1.c -Itests#; s#build/san/test_\$t#$S/bin/$1#" $S/line.txt)"
