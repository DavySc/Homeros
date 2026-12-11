#!/bin/bash
cd /home/claude/Homeros
export PATH=$PWD/tools-env/bin:$PATH SQL_SA_PASSWORD=$(cat /tmp/sa.pw) SQL_PG_PASSWORD=$(cat /tmp/pg.pw)
for t in "$@"; do
  s=$(date +%s)
  if make -s $t > /tmp/check-$t.log 2>&1; then r=PASS; else r=FAIL; fi
  echo "$t $r $(( $(date +%s) - s ))s $(git rev-parse --short HEAD)" >> /tmp/check-results.txt
done
echo done >> /tmp/check-results.txt
