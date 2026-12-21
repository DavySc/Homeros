#!/bin/bash
# shards3.sh: every TESTS=sql_editor plant of tests/plants/sql.txt at c85e699b, three shards in three trees beside three new server pairs (fast2.sh unchanged)
R=/home/claude/rv3
bash $R/repro/fast2.sh $R/s00 /home/claude/rv2/wt4 msa > $R/s00.out 2>&1 &
bash $R/repro/fast2.sh $R/s01 /home/claude/rv2/wt5 msb > $R/s01.out 2>&1 &
bash $R/repro/fast2.sh $R/s02 /home/claude/rv2/clean msc > $R/s02.out 2>&1 &
wait
