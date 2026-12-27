#!/bin/bash
# each target of `make check` on its own, so one failure (no SQL servers here) does not hide the rest
export PATH=/home/claude/tools-env/bin:$PATH
cd /home/claude/chk
why3 config detect >/dev/null 2>&1
for t in compilers test flows tsan debug-dirs win fuzz conform org-conform undo-diff lean frama specs dupes unused stack mcdc trace; do
  s=$(date +%s); make $t >/tmp/chk-$t.log 2>&1; echo "$t exit $? $(( $(date +%s) - s )) s" >> /tmp/chk.summary
done
echo done >> /tmp/chk.summary
