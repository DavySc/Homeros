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
