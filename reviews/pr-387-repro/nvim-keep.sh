#!/bin/bash
real=/home/claude/Homeros/tools-env/bin/nvim
args=("$@")
[ -n "$ORACLE" ] && args=("${@//src\/keys\/ex_oracle.lua/$ORACLE}")
timeout 19 "$real" "${args[@]}"; rc=$?
if [ -n "$KEEP" ]; then for a in "$@"; do if [[ $a =~ (/tmp/test_keys_ex[A-Za-z0-9]+)/(out\.[0-9]+) ]]; then d=${BASH_REMATCH[1]}; f=${BASH_REMATCH[2]}; mkdir -p $KEEP/$(basename $d); [ -f $d/cases ] && [ ! -f $KEEP/$(basename $d)/cases ] && cp $d/cases $d/text* $KEEP/$(basename $d)/ 2>/dev/null; [ -f $d/$f ] && cp $d/$f $KEEP/$(basename $d)/$f; fi; done; fi
exit $rc
