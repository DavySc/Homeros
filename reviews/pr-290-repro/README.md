Repro for reviews/pr-290.md. ms.sql, ms2.sql (sqlcmd) and pg.sql (psql) make
the rvdb databases. The connections file (chmod 600) in /tmp/shot/cfg/homeros/sql:
`ms mssql 127.0.0.1 sa master trust pass=...` and `pg pg 127.0.0.1 postgres postgres trust pass=...`;
/tmp/shot/w/q.sql any query. drive.py runs build/san/homeros -t in a pty (pip pyte);
d.sh ROWS key wait key wait ...; msv and pgf are the key lists that open the
SQL Server Views and PostgreSQL Functions folders.
Finding 1: ./d.sh 40 $(cat msv) '/my\r' 0.3 K 4 gg 1   (the trace is in /tmp/raw.log)
Finding 2: ./d.sh 40 $(cat pgf) '/Odd\r' 0.3 gd 4 j 1
Finding 3: psql on postgres:15: select to_regprocedure('public.v');
Finding 4: ./d.sh 40 $(cat pgf) '/ f$\r' 0.3 K 4
rv.txt: fast.sh rv.txt (planted bugs, in a worktree at /home/claude/pl).

Second and third pass: rv2.txt (at ca0c51b5) and rv3.txt (at c22810af) are my planted bugs; gen.sh runs
plants by their own make target (flows, test_sql_editor). A second pair of servers that shares no database
with a make check running beside it: a container `netbox` (sleep infinity), SQL Server and PostgreSQL with
`--network container:netbox`, and the runner under `nsenter --net=/proc/<netbox pid>/ns/net`.
Finding 5: ./d.sh 40 $(sed 's/Views/Procedures/' msv) '/enc\r' 0.3 '\x17l:q\r' 1 gd 4 '/pp\r' 0.5 gd 4
Fourth pass (4d595f79): rv4.txt are my planted bugs there. fuzz_debug_dwarf-crash is the input on which
main's build/fuzz/fuzz_debug_dwarf reports dwarf.c:43 (not this PR's code): build/fuzz/fuzz_debug_dwarf FILE.
