#!/bin/sh
# PR 235 review: seton.sh OLD NEW  (two bombus commands)
# Each statement below, then a select with capitals in bare names and no
# spaces, on the next line.  Prints the select as each command leaves it
# where they differ.
old=$1; new=$2; t=$(mktemp)
while IFS= read -r p; do
	printf '%s\nselect Abc,B from Tbl where Abc<1\n' "$p" > "$t"
	o=$("$old" -q - < "$t" | tail -1); n=$("$new" -q - < "$t" | tail -1)
	if [ "$o" = "$n" ]; then echo "same   | $p"; else echo "DIFFER | $p => $n"; fi
done <<'END'
set nocount on
set xact_abort, nocount on
set ansi_padding ON
SET NOCOUNT ON -- quiet
set nocount on /* x */
set identity_insert dbo.T on
set statistics io on
set statistics time, io on
alter database current set query_store = on
alter database Db set allow_snapshot_isolation on
set nocount off
set nocount on;
set lock_timeout 100
set transaction isolation level read uncommitted
set @x = 1
alter table dbo.T set (lock_escalation = auto)
drop index IX on dbo.T
grant select on dbo.T to Abc
dbcc traceon (1222) with no_infomsgs
use Db
alter index all on dbo.T rebuild
disable trigger all on dbo.T
create index IX on dbo.T (a) with (online = on)
truncate table dbo.T
drop table if exists dbo.T
alter table dbo.T drop column B
revert
checkpoint
alter database Db set recovery simple with no_wait
alter table dbo.T add constraint FK foreign key (a) references dbo.U (a) on delete cascade
END
rm -f "$t"
