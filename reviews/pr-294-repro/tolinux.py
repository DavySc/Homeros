#!/usr/bin/env python3
"""sql.log (statements.txt's, a statement a line) as a script for Db2 for Linux's
command line: python3 tolinux.py sql.log > run.sql; docker cp it and
/mnt/project-files/db2-explorer/setup.sql into mirror.gcr.io/ibmcom/db2, then
db2 -td@ -f setup.sql; db2 -td@ -f run.sql.  ambiguous.sql adds finding 1's
procedure of a table's name first."""
import sys
seen = []
for l in open(sys.argv[1]):
    l = l.rstrip("\n").replace("\\n", "\n")
    if l not in seen: seen.append(l)
print("connect to T@")
for i, s in enumerate(seen):
    print("echo ####%d@\n%s@" % (i, s.rstrip() if s.startswith("BEGIN") else s.rstrip().rstrip(";")))
