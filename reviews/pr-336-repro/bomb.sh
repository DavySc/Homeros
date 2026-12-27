#!/bin/bash
# run one test binary in its own PID namespace for $2 seconds; report the test's own result and how many times it started
# (each start makes one /tmp/sqlfmt_dialectXXXXXX folder).  Everything in the namespace dies with it.
rm -rf /tmp/sqlfmt_dialect*
unshare -pf --mount-proc bash -c "$1 > /tmp/bomb.out 2>&1 & p=\$!; sleep $2; ls /proc | grep -c '^[0-9]' > /tmp/bomb.procs; kill -9 -1"
echo "first lines of output: $(head -2 /tmp/bomb.out | tr '\n' '|')"
echo "processes alive after $2 s: $(cat /tmp/bomb.procs)   starts: $(ls -d /tmp/sqlfmt_dialect* | wc -l)"
rm -rf /tmp/sqlfmt_dialect*
