#!/bin/bash
# shrinkall.sh FOUND.json COUNT: shrinks each difference on the PR's build, then runs the small case on main's
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
cd /home/claude/rev/repro
for i in $(seq 0 $(($2 - 1))); do
  python3 shrink.py /home/claude/pr $1 - $i 2>&1 | tail -3 > /tmp/sh.$$
  cat /tmp/sh.$$
  head -1 /tmp/sh.$$ | python3 -c "import sys,json; json.dump([json.loads(sys.stdin.read())], open('/tmp/one.$$.json','w'))" && python3 run.py /tmp/one.$$.json /home/claude/base | tail -1
done
