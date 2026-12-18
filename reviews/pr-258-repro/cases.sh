#!/bin/bash
# cases.sh: the behaviour probes of the review, each through the real key dispatcher (probe.c), beside the second pair of servers
cd "$(dirname "$0")"; export ASAN_OPTIONS=detect_leaks=0   # f3-leak.sh is the run with leak reports on
ex() { echo "=== $1"; shift; "$@" | grep -v "^wins" | cut -c1-200; }
# SQL Server: 14 objects (ms-setup.sql), gd on each name of ms-q.sql  -> ms1.out
SETUP="$(cat ms-setup.sql)" ./c.sh ms "$(cat ms-q.sql)
" 0 9 '<gd><show><q><go:1,12><gd><show><q><go:2,20><gd><show><q><go:3,12><gd><show><q><go:4,16><gd><show><q><go:5,6><gd><show><q><go:6,20><gd><show><q><go:7,6><gd><show><q><go:8,6><gd><show><q><go:9,6><gd><show><q><go:10,8><gd><show><q><go:11,6><gd><show><q><go:12,20><gd><show><q><go:13,6><gd>' > ms1.out
# PostgreSQL: pg-setup.sql, gd on each name of pg-q.sql  -> pg1.out
SETUP="$(cat pg-setup.sql)" ./c.sh pg "$(cat pg-q.sql)
" 0 9 '<gd><show><q><go:1,9><gd><show><q><go:2,9><gd><show><q><go:3,9><gd><show><q><go:4,16><gd><show><q><go:5,16><gd><show><q><go:6,16><gd><show><q><go:7,24><gd><show><q><go:8,16><gd><show><q><go:9,24><gd><show><q><go:10,7><gd><show><q><go:10,24><gd>' > pg1.out
ex "a file of that name there already" env FILES=ms/dbo.hkp258.sql ./c.sh ms 'exec dbo.hkp258
' 0 10 '<gd><show>'
ex "a buffer of that name there already, edited, not written" ./c.sh ms 'exec dbo.hkp258
' 0 10 '<gd>ccmy edit<Esc><q><go:0,10><gd><show>'
ex "no connection" ./c.sh none 'exec dbo.hkp258
' 0 10 '<gd><show>'
ex "Visual mode: gd, CTRL-]" ./c.sh ms 'exec dbo.hkp258
' 0 10 've<gd><show>ve<C-]><msg><show>'
ex "CTRL-]" ./c.sh ms 'exec dbo.hkp258
' 0 10 '<F5><wait><C-]><msg><show>'
ex "in the results: the language server's" ./c.sh ms 'exec dbo.hkp258
' 0 10 '<F5><wait><res><gd><show>'
ex "while a query runs" ./c.sh ms 'waitfor delay '"'"'00:00:01'"'"' exec dbo.hkp258
' 0 34 '<F5><gd><show><wait><show>'
ex "undo in the new buffer" ./c.sh ms 'exec dbo.hkp258
' 0 10 '<F5><wait><gd>xu<show>u<show>'
ex "gd, then to the results window before the answer" ./c.sh ms 'exec dbo.hkp258
' 0 10 '<F5><wait>gd<res><msg><show>'
ex "gd, then Insert mode before the answer" ./c.sh ms 'exec dbo.hkp258
' 0 10 '<F5><wait>gdityped<msg><show>'
ex "gd then Ctrl-C at once" ./c.sh ms 'exec sp_who
' 0 6 'gd<C-c><msg><show><sleep>'
ex "an open transaction: gd, TRAN stays" ./c.sh ms 'begin tran
exec dbo.hkp258
' 1 10 '<F5><wait><gd><show><q><show>ggdGirollback<Esc><F5><wait>'
ex "a quote in the name, @var, #temp, a name of 300 bytes" ./c.sh ms 'exec [it'"'"'s]
select @x, #t.a from #t
exec aaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbbaaaaaaaaaabbbbbbbbbb
' 0 7 '<gd><show><go:1,8><gd><show><go:1,12><gd><show><go:2,8><gd><show>'
ex "gd then K then F5 in the query" env RES=1 ./c.sh ms 'exec dbo.hkp258
select * from hkt258
' 0 10 '<F5><wait><gd><q><go:1,16>K<sleep><sleep><show><F5><wait>'
ex ":Compare ms mt, gd, :Compare again" env RES=1 ./c.sh ms 'select db_name() as d
exec dbo.hkp258
' 1 10 ':Compare ms mt<CR><sleep><sleep><show><go:1,10><gd><show><q>:Compare ms mt<CR><sleep><sleep>'
ex ":Connect ms/hk258db, gd, edit, F5: the edit lands in hk258db" env RES=1 ./c.sh ms 'exec dbo.hkp258
' 0 10 ':Connect ms/hk258db<CR><gd><show>:%s/the one/EDITED/<CR><F5><wait><q>ggdGiselect iif(object_definition(object_id(N'"'"'hk258db.dbo.hkp258'"'"')) like '"'"'%EDITED%'"'"','"'"'yes'"'"','"'"'no'"'"') as there, db_name() cur<Esc><F5><wait><sleep>'
ex "PostgreSQL: a function edited and applied with F5" env RES=1 ./c.sh pg 'select hkf258(1)
' 0 9 '<F5><wait><gd>:%s/x + 1/x + 41/<CR><F5><wait><show><q><F5><wait>'
ex "PostgreSQL: the server's error" ./c.sh pg 'select hkf258(1), a.b.c.d
' 0 20 '<F5><wait><gd><show>'
ex "backslashes, Unicode, a tab, the word NULL in the text" env SETUP='create or alter procedure hkesc as select N'"'"'C:\new\table\\x'"'"' as p, N'"'"'üñ → λ'"'"' as u, '"'"'	tab'"'"' as t -- NULL
go
create or alter procedure hknull as
select NULL' ./c.sh ms 'exec hkesc
exec hknull
' 0 6 '<F5><wait><gd><show><F5><wait><q><go:1,6><gd><show>'
