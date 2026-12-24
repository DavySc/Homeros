#!/bin/bash
# shards4.sh: every TESTS=sql_editor plant of tests/plants/sql.txt at dd3e825f, three shards in three trees beside three new server pairs (fast2.sh unchanged), then the reviewer's own (rv4.txt)
R=/home/claude/rv4; F=/home/claude/rv/wt2/reviews/pr-258-repro/fast2.sh
bash $F $R/s00 /home/claude/rv2/wt4 msa > $R/s00.out 2>&1 &
bash $F $R/s01 /home/claude/rv2/wt5 msb > $R/s01.out 2>&1 &
(bash $F $R/repro/rv4.txt /home/claude/rv2/clean msc > $R/rv4.out 2>&1; bash $F $R/s02 /home/claude/rv2/clean msc > $R/s02.out 2>&1) &
wait
echo ALL_SHARDS_DONE
