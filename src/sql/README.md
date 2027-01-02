# src/sql/: package 22, SQL in Homeros

The plan Davy approved (2026-11-21): https://claude.ai/artifact/ADFopM6MbLnECk7RMrb6Gn.
The evidence behind it: the knowledge base in the project files,
`sql-refactor-kb/` (chapters 10 to 13, lessons L1-L53), and the prototype
branch `claude/project-thread-osg6me`, which is never merged.

| File | What |
|---|---|
| `net.c` | one non-blocking connection: socket, TLS on OpenSSL memory buffers, certificate check; a value's text escaped for one cell |
| `tds_send.c` | what goes to SQL Server apart from the login: a batch as UTF-16 and its packets (proved down to machine code, `design/proofs/c`) |
| `tds.c` | SQL Server (TDS 7.4): prelogin, TLS, SQL login, the token reader, cancel, every type as the server's CONVERT shows it (varchar read as code page 1252, the code page of Davy's servers: another code page shows wrong) |
| `pg.c` | PostgreSQL (protocol 3.0): SSLRequest, TLS (or plain text when the server has none and the line says `trust`, as libpq's `sslmode=prefer`), SCRAM-SHA-256, simple queries, cancel on a second connection, values in the server's own text |
| `db2.c` | Db2 for i (the IBM i database host server, TLS on 9471): the SHA-1 password substitute, SQL naming with the line's schema as the default, prepare and fetch in blocks or execute, cancel on a second connection; values as the server's own VARCHAR shows them, character data in CCSID 37, 1140, 273, 1208, 1200 and 819 (`ccsid.inc`, recorded from an IBM i 7.5) |
| `ora.c` | Oracle Database 12.1 and later (Oracle Net and TTC, as python-oracledb's thin mode speaks them; no Oracle client installed): a login with a 12c or 11g password verifier, the server proving its key too, statements cut as SQL*Plus cuts them, DBMS_OUTPUT, compilation errors, cancel on the same connection (`design/specs/OraCancel.tla`), every type decoded here |
| `ch.c` | ClickHouse (its HTTP interface, 8123 or with TLS 8443): a statement a request, cut as its own lexer reads them, rows as TabSeparatedWithNames, a server session for `SET`, `USE` and temporary tables, cancel by `KILL QUERY` on a second connection (`design/specs/ChCancel.tla`) |
| `db.c` | one interface over the five clients, for the editor and the tests |
| `run.c` | a script's batches, split on GO as sqlcmd 18 splits them (`GO n` too); the @variables a batch uses undeclared |
| `flow.c` | the rows after each step of a query: its clauses found in `tsql.h`'s tokens, the query that counts them, the notes beside its lines |
| `sql.c` | the editor's side (`include/sql.h`): F5, Alt+Break and Ctrl-C, the results split, the connections file, `:Connect`, `:Declare`, the catalog for completion |

## Running queries

In a `.sql` buffer, F5 runs the selection, or the whole buffer when nothing
is selected (SSMS). It sends that text or nothing: a Ctrl-V block, a NUL,
a byte that is not UTF-8, a file reloaded while F5 asks for a `:Declare` and
a `:Declare` value that leaves a comment or a quote open (the batch's first
line would be in it) are refused with a message. Alt+Break cancels the run, and so does Ctrl-C while a run is going (a terminal sends no Break); otherwise Ctrl-C is Vim's. The results come in
a split below the query, which SPC r opens and closes, as SSMS's grid:
columns as wide as the names and the first 500 rows (40 cells at most, a
longer value cut with a …; Enter on a cell opens its whole value in a
split), row numbers, NULL in its own colour, each set's row count; the
messages as they come, under a Messages rule, errors in red (one that comes
inside a set waits for the set's end). When the results show in another
frame (a tab page), F5 writes there and the cursor and frame stay where
they are (Davy, 2026-12-06); SPC r shows them here too. The terminal shows
one tab page at a time, so there they split here. Enter on an error's
`Msg .., Line n` line, or the line under it, goes to that line of the
query, counted from the first line of the batch the error came in, as
SSMS's double-click; on the other servers' `(at character n)` to that character
of the query. A line in a procedure (`Procedure p, Line n`, SSMS's form) is
the procedure's, so Enter only says so. Lines count in the query as it is
now. If the query is shown nowhere in this frame, the previous window shows
it.
A set's rows show once 500 are in or
200 ms have passed. The split's status line is SSMS's bar: success or
errors, the rows, the time, the connection. The clients mark names, rows,
NULLs, errors and each statement's end with bytes UTF-8 never holds
(`net.h`), which `sql.c` lays out by. SQL Server scripts run batch by batch, split on GO. PostgreSQL runs
the text as one query.

A SQL Server run that uses an @variable it does not declare (a selected
SELECT whose DECLARE is above it) asks for it, as DataGrip asks for a
query's parameters: F5 types `:Declare @a ` on the command line, followed by
the file's own `DECLARE @a` type and value if it has one, and Enter runs. The value is
kept for that buffer and goes as `DECLARE @a int = 3;` in front of each
batch that needs it, on the batch's first line, so the server's line
numbers stay right. `:Declare @a int = 5` changes it, `:Declare @a` forgets
it, and `:Declare` lists them. The kept value wins over an edited
`DECLARE` in the file, so each batch's results start with the `DECLARE` line
that ran (Davy, 2026-11-27). `tests/test_sql_vars.py` checked which
variables a batch lacks against the server's own answer.

`:Compare a b c` (2 to 8 connections; Davy, 2026-12-06: the same view
across databases) runs the query, or the selection, on each one named, each
into results of its own, side by side below the query in the order named;
the cursor stays. Each run has its own session beside the query's own and
takes the query's `:Declare` values. Once every run is in, each is laid out
again from its own text with the widest column widths of them all, set by
set, and its rows paired with the others' by key (Davy,
2026-12-06: rows matched by a key column, as SSMS's Data Compare): the first
column is the key, rows go in the keys' order (keys of digits only first, as
numbers, so 9 before 10; then the others by their bytes, so `-5`, `2.5` and
`007` go as text), a key a run lacks is an empty line there, as Neovim's diff
filler, so each key is on the same line in every window. A row whose key
some run lacks has its number marked (DiffAdd's colour), a cell that differs
from another run's is marked (DiffText's), and a filler line is marked
(DiffDelete's). A key that repeats pairs in order: the second with the
second. The row numbers and `(n rows)` count the run's own rows; with the
fillers every run has as many lines, so their numbers are as wide.
`:Disconnect` in the query logs out of its comparison's connections too.
F5 or SPC l in the query closes the whole comparison, every window of it,
and runs into the query's own results (Davy, 2026-12-07).

SPC l shows the estimated plan of the selection, or the whole buffer, in the
results, as SSMS's Ctrl+L: `SET SHOWPLAN_XML ON` goes in a batch of its own
before the run's batches and `OFF` after them, so nothing runs (an UPDATE
leaves its rows as they were). SPC L turns on, and again off, the actual
plan for every later F5 (SSMS's Ctrl+M: `SET STATISTICS XML`); the grid is
as before, each statement's plan after its rows, and a cancel still turns
the setting off. A plan is Plan Explorer's tree grid rather than SSMS's
canvas (`plan.c`, from the server's showplan XML): per statement SSMS's
`Query n: Query cost (relative to the batch)` line and the statement's first
line, then one operator a line, indented by depth, with its share of the
statement's cost (its subtree's cost less its children's, as SSMS), its
estimated rows for all executions, the actual rows (summed over threads),
and a `!` with the reason where SSMS shows a warning or the estimate is off
by 10 times or more; then SSMS's green banner for each missing index, its
CREATE INDEX on one line to yank. Rounding against SSMS's own numbers is
not yet compared (**hypothesis**: SSMS rounds to whole percents).
On PostgreSQL, as pgAdmin's Explain: SPC l sends each statement of the
selection (Bombus's statements, `sqlfmt_units`; EXPLAIN takes one) as
`EXPLAIN (FORMAT JSON)`, and with SPC L on, F5 sends each as
`EXPLAIN (ANALYZE, FORMAT JSON)`, which runs it but returns the
plan, not its rows. Either way the statements go between `BEGIN` and
`ROLLBACK` (a savepoint and `ROLLBACK TO` inside a transaction already
open), so ANALYZE's changes are undone (Davy, 2026-12-06), and so is a
statement Bombus might read as two; in a failed transaction nothing is
added and EXPLAIN fails with the server's error. The same tree grid, with
`Query n: Total cost` (pgAdmin's; Postgres plans each statement alone, so
there is no batch to share), the statement, and per operator its node type
(with its join type or operation), table and index. Costs are the
server's, one execution's: a nested loop's own cost holds its inner side's
reruns, as PEV2 draws it (copied from its plan-service.ts,
`calculateExclusives`). A child may cost more than its parent (a LIMIT
stops it early), so a share is of the costliest subtree (PEV2's
`maxTotalCost`), and none is over 100% (**proved** by the arithmetic: an
operator's own cost is at most its subtree's, which is at most the
costliest). Rows are for all executions, as SSMS's: ANALYZE's loops for
both columns; in an estimated plan, a nested loop's inner side once a row
of the child before it (explain.dalibo's rule; explain.c lists an InitPlan
first), except below a Materialize or Memoize, which run as often as the
loop around them. Under a Gather a process's rows are the total over
Postgres's parallel divisor (costsize.c's `get_parallel_divisor`: 2.4 for 2
workers, the leader taking part), so they are times it, over the processes
ANALYZE ran (Workers Launched and the leader). Against the server's own
numbers: tests/test_sql_plan.c's goldens hold eight plans from PostgreSQL
17; the Materialize and Memoize ones agree with the server's `EXPLAIN
ANALYZE` text (the nested loop 95%, the outer scan 54%, every row count as
rows times loops; **measured**, 1 run each); the reviewer's oracle (`reviews/pr-233-repro/oracle_pg.py`) is
the broader check (**hypothesis** until it runs on this rule). An error's place has
EXPLAIN's prefix taken off, so Enter lands on the query's character. A
selection holding no statement Bombus reads (CREATE VIEW) says so. The
BEGIN, ROLLBACK and EXPLAIN tags are not shown.

### Row counts

SPC m r (Davy, 2026-12-27) shows beside each line of the SELECT under the
cursor how many rows are left there: after each JOIN, each condition of the
WHERE, the GROUP BY and the HAVING, in each side of a UNION and each query
of a WITH. A condition says how many rows it `drops`, a JOIN that makes more
says how many `for each` row before it, in the warning colour. SPC m r again
takes the counts away, and so does any change to the text. `:Why o.id = 3`
(SPC m w types `:Why `) counts only the rows for which that holds, and the
step where the last one goes says `lost here`; the names are the query's own
(`orders o` is `o`).

`flow.c` finds the clauses with Bombus's lexer, so a word in a string, a
comment, a bracket or a CASE is none. It sends one SELECT, a `UNION ALL` of a
`count(*)` a step, made only of prefixes of the query's own text. A WHERE
with an OR outside brackets is one step. Grouped rows count as groups. A
WITH that reads its own rows (a recursive one) shows no counts inside, since
one step of it is no query; what reads it does. A statement that reads a
table variable is refused with a message: the variable is empty outside its
own batch. It sends nothing but a SELECT, on the query's own connection, so the query sees
its temp tables; a `:Declare` is asked for as F5 asks. What it costs: about
as many runs of the query as it has steps. On a query over 1,000,000 rows
(**measured**, medians and ranges of 9 alternating runs) SQL Server took 405
ms (387 to 420) for the counts and 63 ms (58 to 72) for the query; one pass
over the WHERE took 530 (503 to 578), a statement a step 755 (632 to 822).
PostgreSQL took 2,061 ms (1,832 to 2,703) and 204 ms (166 to 227); one pass,
1,889 (1,576 to 2,147), and a statement a step, 2,156 (1,721 to 2,276), are
no measurable difference there.
Ctrl-C cancels.

On PostgreSQL the counts go in a transaction rolled back after them, a
savepoint in one already open, so a failed count leaves Davy's transaction
as it was and a function that writes leaves nothing. SQL Server rolls the whole
transaction back at some errors inside a SELECT (a value that will not
convert, Msg 245; **measured**), so there nothing is counted while one is
open.

`tests/test_sql_flow.py` compares the counts with the counts of the parts a
random query was made of, recursive WITHs and an INSERT's WITH included:
13,200 queries, 66,632 counts on SQL Server 2022 and PostgreSQL 17, 0 differ
(**measured**, seeds 1 to 22). Oracle's are tried by
the flow test only, Db2's not at all. Limits: DISTINCT, TOP and LIMIT have no
step; PostgreSQL's `E'x\' and y'` and Oracle's `q'[x' and y]'` end at their
inner quote for the lexer, so the AND in them is taken for the WHERE's, and
the server refuses the counts with a syntax error; Oracle's hierarchy after
a WHERE has none, so the counts above it are of the rows before it; a
condition that only a later one keeps from failing (`1 / x = 2 and x <> 0`)
can fail in its count, which has no later ones.

### An UPDATE or DELETE before it happens

SPC m p (Davy, 2026-12-27) shows in the results what the UPDATE or DELETE
under the cursor would do: each row its own FROM and WHERE find, each column
it sets, now and `new`, then the whole row. With a join, `matches` says how
often a row is matched: more than once, and the server keeps one of the new
values without a word. `flow.c`'s `preview()` makes one SELECT of the parts
of the statement's own text, so it takes no locks an UPDATE would, unlike a
run rolled back, which is what DataGrip's makers advise.

It changes no table. SQL Server runs a statement behind another with no `;`
between, so there the SELECT is alone in brackets, in which its grammar has
only a query: whatever statement the text brings along is a syntax error, and
a batch with one runs nothing (**measured**: WRITETEXT, UPDATETEXT,
RECONFIGURE, REVERT, SETUSER, EXEC, CHECKPOINT and ADD SENSITIVITY
CLASSIFICATION, each behind a FROM and behind a WHERE). Each of the row
counts is in brackets too. A text whose own brackets or quotes do not close is
refused (`tests/fuzz_sql_flow.c`: nothing outside the brackets but the WITH
and the OPTION). On PostgreSQL the SELECT runs in a READ ONLY transaction,
rolled back after it, or a savepoint made so, and the server itself refuses a
change; that no COMMIT gets in before it rests on Bombus and the lexer
cutting the text where the server does (**hypothesis**; a string like
`E'\''` is refused). A function may still do what READ ONLY allows, such as
take an advisory lock. Oracle and Db2 for i run what starts with SELECT or
WITH as a query. A sequence's next number, which a SELECT would take for
good, and OPENQUERY, OPENROWSET and OPENDATASOURCE are refused. As with the row counts, nothing is previewed while
SQL Server has a transaction open.

`tests/test_sql_flow.py` runs random UPDATEs and DELETEs and rolls them back,
and compares the rows and values each returns with its preview: 13,200
statements, 1,108,496 rows on SQL Server 2022 and PostgreSQL 17, 0 differ;
8,708 of the rows had more than one possible value, and got one of those
shown (**measured**, seeds 1 to 22). Oracle's are tried by the flow test
only, Db2's not at all. Limits: a value is shown before it becomes the
column's type (1.7 for an int column); triggers and constraints are not
shown; `NEWID()` and the like differ when it really runs; TOP takes the first
rows of the join, not of the table; a view changed through a join has no
`matches`, so the server refuses its preview. `(a, b) = ..`, `@v = ..`,
`a.write(..)`, a cursor's row and MERGE are refused with a message, and so is
a FROM in which SQL Server's own rule needs more than the text (`t` and
`s2.t`; a name without a schema is taken for `dbo`'s: with
another default schema that has a `t` too, `UPDATE t .. FROM dbo.t` is previewed
on `dbo.t`, while the server changes the other). The row
counts do not read `WITH XMLNAMESPACES`.

## Is it still the same query?

SPC m s (Davy, 2026-12-27) compares the SELECT under the cursor with the one
its file has on disk (the statement of the same number; both texts must have
as many), or two selected statements with each other. A rewrite that loses a
row often shows no difference on the data one has: no customer without
orders today. So both queries run first on 300 tiny databases made up for
them (`same.c`), then on the data there is, and the rows only one of them
gives go to the results, `before` or `now`, the smallest made-up database
that shows it with its tables above. A database on which one of them gives
an error and the other its rows differs too, the error as its row; where both
give one (or, on PostgreSQL, the first does, which ends the batch: each goes
first on every other database) it is counted and said. SQL Server and
PostgreSQL only.

Nothing is created on the server: each database is a WITH in front of the
query, whose tables hide the real ones (`flow.c`'s `flow_over()` takes the
schema off their names). The catalog gives the columns' types, NOT NULLs,
unique and foreign keys, and every made-up database keeps them, so a
rewrite that is right because of a key is not called wrong; an alias type or
a domain counts as the type it is of, an enum has its labels. The values are the
constants each column meets in either query, those next to them (a number
one less and more, the day before and after, a string cut short), NULL and a
few common ones. A table has up to 4 rows or up to 12, and in half of the
columns most rows repeat the value of another row, so that several rows meet
the same conditions and `HAVING count(*) > 4` has a group. The number of a database
is its seed: the same query gives the same answer.

The rows are compared as a set in which each may come more than once, in
any order. Like the preview, each query is alone in brackets on SQL Server
and READ ONLY on PostgreSQL. In brackets SQL Server takes no ORDER BY, so it
goes, unless TOP or OFFSET needs it: then the query stands in a FROM, which
takes no unnamed column and no name twice, so such columns are c1, c2, … there
(`sys.dm_exec_describe_first_result_set` counts them). Refused with a message: what is not one
SELECT, INTO, FOR XML and FOR JSON, a table variable, a sequence's next number,
a WITH query named as a table, two tables of one name, a transaction open.

Finding no difference is no proof. **Measured** on random queries over five
tables, each with one mistake put in: of the pairs whose rows differ on 200
orders the made-up databases show 167 of 171 on PostgreSQL and 60 of 61 on
SQL Server, and 20 and 4 more pairs that those orders hide.
`tests/test_sql_same.py` holds 109 rewrites with what is known of each, 63 of
them wrong: 0 answers differ. Not seen, or seen wrongly: CHECK constraints
and triggers are not kept, so a rewrite that is right only because of one is
called wrong; so is one that puts a view's text or a computed column's
expression in its place, since both are made up as if they were a table and a
column of their own; a NOT NULL column of a type no values are made of (`image`,
ranges, composite types) is NULL; a foreign key the server was told not to
check is kept; the names and the order of the columns' headings, and the order
of the rows, are not compared; TOP or LIMIT among equal rows may take others,
and `NEWID()` or `GETDATE()` give others, each run; a function, or a table
written with its database (this one's too), is read for real; data others change between the two runs
differs.

Completion (package 19) asks `sql_catalog` for the names of the buffer's
connection, or of another database on its server: one list, sorted, of the
tables, views, routines, sequences, synonyms, types, schemas and databases
with their columns and parameters (`names.c` holds each server's queries),
so a word's first key takes 1.5 to 3.1 ms with 3,000 tables (**measured**).
What a query's names mean, `src/snip/scope.c` works out: CTEs, derived
tables, APPLY and LATERAL, `inserted`, `EXCLUDED`, aliases in ORDER BY,
quoting. `tests/snip_scope.txt` holds 768 random queries with SQL Server
2022's, PostgreSQL 16's and Oracle 23's own answers, and no name differs
(**measured**; `src/snip/conform/scope.py` makes more); the rules for Db2 rest on
IBM's manual (**hypothesis**). Where a select-list item starts it also offers window
functions by what they compute ("running total of amount"), grouped and
ordered as the query's own ORDER BY says; about 47,000 of them ran on the four
servers and none was refused (**measured**; DESIGN.md, New approaches). Quoted names read back as themselves
(**proved**, `design/proofs/Quote.lean`). Ctrl-Space in Insert mode opens
the list where no word is typed yet. When a buffer
on a connection is first shown, with no F5 (Davy, 2026-12-25: "Yes it
may"; IntelliSense needs a connected window), one query reads them on a
connection of its own, in the background; every buffer on that connection
shares them. Looking up a server's name, or a named instance's port, waits
in place, so a child, `homeros --sql-host`, does it first. A login nobody
asked for is made once: one that fails is tried again only at an F5's
login or a `:Connect`, since a wrong password tried at every file would
lock the account.
They are read again at a later login if that failed, after `:Connect`,
after a run whose text has CREATE, ALTER, DROP, RENAME, `sp_rename` or
SELECT INTO (in a transaction: at the end of the run that ends it) and
after R in the explorer (Davy, 2026-12-23); completion offers the names
before until the new ones are in, also when that read fails. `design/specs/SqlCat.tla` models it.

A buffer's connection comes from `$XDG_CONFIG_HOME/homeros/sql`
(`~/.config/homeros/sql`). The longest `dir` line whose folder holds the file
names it, and `:Connect name` sets another one, `:Connect name/db` that
one with database db:

```
# name  mssql|pg|db2|oracle|clickhouse  host[\INSTANCE][:port]  user  database  [trust] [color=red]  [pass=...]
# group Production
work    mssql   sql01.corp   davy  Sales     trust color=red  pass=secret
# group Local
local   pg      localhost    davy  postgres
dir ~/work/sql work
dir ~/notes/db local
```

A `db2` line is a Db2 for i (port 9471 unless given): its user and a
`pass=` always, its database the default schema (`-`: the user's own), so
unqualified names go nowhere else; a server that does not take the schema
ends the connection. Its batch is cut on `;` outside strings, comments
(nested ones too) and BEGIN … END, IF, CASE and the loops, a statement each
request (Davy, 2026-12-23: "dbeaver and vscode showed quirky behaviour in
multistatement files and we don't want that"). An IF outside BEGIN … END goes
out whole, for the server to refuse: cut at its first `;`, its second
statement would run whatever the test says. **Measured**: the 25 statements
of `tests/db2split.sql`, which Db2 for Linux 11.5 takes one by one, and
480,000 random ones of the review of PR 309's generator (blocks in blocks,
columns and aliases named BEGIN, IF, DO). A net under it: no statement
starts with END, ELSE, ELSEIF, UNTIL or WHEN, so when a piece does (a block
cut in two, or a stray END) nothing of the script runs. The statements after an error run too (Davy, 2026-12-23); an error
ends in its statement's `(at character n)`, where Enter goes. A CALL
shows every result set the procedure returns, in the order it gives them, as
SSMS does: SQLERRD(2) of its answer counts them (IBM's SQLCA description),
each is opened (0x1804), fetched and closed with 0xF2, which keeps the
others, as IBM's JTOpen 20.0.7 does (**hypothesis**: right on a Db2 for i;
**measured** against `tests/db2host.py` only). OUT parameters are not
shown. Completion reads the columns of
that schema only from QSYS2.SYSCOLUMNS (the catalog holds every
library's). K shows the object, its columns, indexes, constraints and
parameters from QSYS2, by its long or its system name, a name without a
schema in CURRENT SCHEMA (a table and a routine of one name: K shows
both, `gd` the table; in the explorer the one the cursor is on); `gd` opens what `QSYS2.GENERATE_SQL` writes (a
table's too), read back from its file in QTEMP, after the schema it was
read in. The explorer lists the schemas, those named `Q…` and `SYS…` in
`System schemas` (QGPL too), and in each its Tables (materialized query
tables too), Views (logical files too), Procedures and Functions, a
routine by its specific name, so each overload is its own (aliases are
not listed); the keys on an
object there (below) are the other servers': Enter takes `FETCH FIRST 1000
ROWS ONLY`, EXECUTE writes a CALL, a VALUES or a SELECT from the table
function with the parameters named, and INSERT and UPDATE leave out
generated columns. That the statements are right on an IBM i is a
**hypothesis**: they were written from IBM's descriptions of the views and
have run only on Db2 for Linux 11.5, on tables of the same names and
columns, with a stand-in for GENERATE_SQL (**measured**: each parses and
gives the rows meant). Not yet: query plans.

An `oracle` line is an Oracle Database: port 1521 unless given, its database
the service (`FREEPDB1`), its user `sys` logged in as SYSDBA, a line without
`pass=` asking for it. With `trust` it is plain TCP, as SQL Developer's
Basic connection is; on port 2484, Oracle's for TLS, TLS with any
certificate. Without `trust` it is TLS with a certificate the system
trusts, and a listener without TLS is refused. The run is cut as SQL*Plus
cuts it: a statement ends at `;`, a PL/SQL block or a CREATE of one at a
line of only `/`; a `/` after a `;` runs nothing again. What a block prints
(DBMS_OUTPUT) comes after it, what a trigger prints after the next block; a
statement that compiles with errors says so, a CREATE of PL/SQL shows
them, and Enter on an error's `(at character n)` goes there. Nothing is
committed until COMMIT, as in SQL*Plus and SQL Developer, so the first
INSERT shows `TRAN` and `:Disconnect` and `:q` refuse until it ends; a DDL
statement commits, which is Oracle's rule. K shows the object (through
synonyms), its columns, indexes, constraints and arguments: 0.2 s, up to
2 s the first time on a server (**measured**, 5 objects); it leaves the
object's number as the session's ACTION. gd opens `DBMS_METADATA`'s text,
a table's too, after the `CURRENT_SCHEMA` it was read in. The explorer
lists the schemas, Oracle's own in `System schemas`, and in each its
Tables, Views, Packages, and Procedures and functions; the keys on an
object there (below) are the other servers': Enter takes `FETCH FIRST 1000
ROWS ONLY`, gd and s's CREATE a table too, EXECUTE writes a block (a
function: a SELECT from dual) that names its parameters, an OUT one left as
a place to fill (a function with one is a block too), and INSERT and UPDATE
leave out virtual and identity columns, so a table of only those has
neither. A name of one or two parts is the schema's own
table, view, routine, package, sequence or type first, a materialized view
before its table (its text takes the server up to 30 s the first time,
**measured**, 0.6 s after). PL/SQL itself reads `"A"."F"` in an object A of the
login's schema before the schema A, so EXECUTE's text needs that object
gone (ORA-00904: **measured**). Dates show as
`YYYY-MM-DD HH:MM:SS`, a NUMBER with all its digits (an exponent past 40),
RAW in hex, a BOOLEAN as 1 or 0, JSON, XMLTYPE and objects as the server
writes them (the query asked again inside a WITH, so one that returns them
cannot be FOR UPDATE); the session keeps the server's NLS settings, so a `TO_CHAR` or
a date literal in the text means what it means there. Against the server's
own text: `tests/test_sql_ora.py`, 3,235 values a run, 0 differ (seeds 1 to 3
on 23ai; seed 9 on 21c and 18c, 1,635 each: **measured**).
Not yet: query plans (SPC l says so), `@`-scripts and SQL*Plus's own
commands (SET, SPOOL), bind variables, the wallet and Kerberos, native
network encryption (a server that insists on it is told so), a listener
that redirects (RAC's SCAN), implicit results. A time zone given by a
region's name shows in UTC. An empty LOB shows as NULL (the server sends the same
for both). A time with an offset follows Oracle's calendar (**measured**:
6,000 values at the ends of months and years, October 1582 and years before
1, against `TO_CHAR`: 0 differ but the leap day of -4712, its first year). A cancel ends a query in 1 to 2 ms, a PL/SQL
loop in about a second, and not a `DBMS_SESSION.SLEEP`, which the server
finishes first (python-oracledb's the same: **measured**). An Oracle buffer
is neither formatted nor linted: Bombus has no Oracle dialect.

A `clickhouse` line (Davy, 2026-12-27) is a ClickHouse server's HTTP
interface: port 8443 with TLS, or with `trust` 8123 in plain text (8443
there: TLS with any certificate); its user `-` is `default`, and a line
without `pass=` logs in without a password. The run is cut on `;` as the
server's own `Lexer.cpp` reads strings, heredocs and comments, each
statement a request, and the ones after an error run too. SET, USE and
temporary tables last while the connection does: they live in a session of
the server's, which it drops after an hour without a statement or when it
restarts; then F5 says so, runs nothing, and the next one logs in again, in
the line's database. After each
result come what it took and its query id (for `system.query_log`), as
clickhouse-client says it: the time and what was read are left out of an
answer over 1 MB, whose header goes out before the end. A `FORMAT` clause's
answer is shown as the text it is. An error amid the rows follows the rows
that came. Ctrl-C ends a statement within a block of it (**measured**: at
most a second, for a block that sleeps one). SPC l asks for `EXPLAIN indexes
= 1` and `EXPLAIN PIPELINE` of each statement that reads (the rest is passed
over, nothing runs), SPC L makes F5 an `EXPLAIN ANALYZE`; both show the
server's own text, not the tree grid. K shows a table's engine, keys, size,
columns with what each takes on disk, indexes and projections, and a
function's description; gd and the explorer's keys are the other servers'.
`:w` and gq leave ClickHouse's SQL as it is, and nothing is linted: Bombus
has no ClickHouse dialect. Limits: a `;` in the data after `INSERT … FORMAT
Values` or the like ends the statement, and a quote inside an Array of
Strings shows without its backslash.

A name no line has is a SQL Server's host (`host`, `host:port`, SSMS's
`host,port`, `host/db`) on the Windows login, alone unless a database
follows: SSMS's Connect with only a Server name and Windows Authentication
(Davy, 2026-12-02). `trust` after it is a line's word (`:Connect sql01
trust`, `:Connect sql01/My Db trust`); the word is cut from every name, so
a database whose name ends in ` trust` is reached only by a line that names
it in its fifth field, never as `name/db`. Typed again with the word, a host
keeps it for the run; after a line's name the word changes nothing. A host that does not resolve leaves the connection
as it was. The picker lists the hosts taken while Homeros runs after the
lines, and a picked `host/db` keeps its host's `trust`. A Windows login
needs Windows; off it the connection says so. Not taken yet: `tcp:host`
and `.` or `(local)`; a line's `host:port` reaches them. A `host,port`
works in a line too.

A named instance, `host\INSTANCE` (Davy, 2026-12-03: some of his servers
have one), in a line or after `:Connect`, gets its port at each connect
from the host's SQL Browser (UDP 1434, MC-SQLR's CLNT_UCAST_INST), as SSMS
does, so a port the instance changes on restart is followed. The connect
waits in place for the Browser's answer, as it waits for DNS, up to a
second: a firewall that drops the question (Windows's does by default)
holds the editor that second at each `:Connect` and F5, and so does a host
without a Browser under Wine (on Linux that one is refused at once); the
choice is DESIGN.md's (New approaches). An instance without TCP says so.
An instance name has at most 32 bytes (MC-SQLR). With a port (`host\INSTANCE,1450`) the Browser is
not asked. PostgreSQL has no instances.

A database `-` is the server alone (Davy, 2026-11-28: "just connect to a
server and see all of the available databases", SSMS's Object Explorer):
its default database, Postgres's `postgres`.

The picker also manages the file (Davy, 2026-12-06: server management
inside the editor, the file still the one truth). After the connections
come `Save host as a connection` for each host `:Connect` took that no
line names, `Use name for this folder` when the buffer's connection, set by
`:Connect`, is not its folder's, and `Edit connections` last. Each opens
the file as an ordinary buffer (made first if missing, owner-only, with
the format above as comments); Save adds `host mssql host - -` (with
`trust` when the host has it) and Use adds `dir folder name`, as an edit
at the end with the cursor on it, so the name can be changed before `:w`
keeps it, as oil applies its buffer. A name in the file has no space, so
no item is a connection's name.

K describes the object the cursor is on, or the selection without its
line break, in the results, as SSMS's Alt+F1. The name is the SQL lexer's
(`tsql.h`): words, `[..]` and `".."` (a closer doubled inside) and `#t`,
joined by dots (`dbo.[Order Details]`, `"s"."t"`, `master..t`), whole
wherever the cursor is on it, without a dot after its last part (`h` of
`h.*`); in a comment or a string there is none. It goes to `sp_help` on SQL Server, and on PostgreSQL to
four queries in `sp_help`'s sets (psql's `\d`): the relation, its columns,
indexes and constraints. A name the server does not know gets its own
error (`Msg 15009`, `relation .. does not exist`); a PostgreSQL function
is not a relation, so K on one says so; a `#temp` table is `sp_help`'s
only in tempdb. Enter on such an error stays: its place is in K's query or
in `sp_help`, not in yours. Elsewhere K stays the language server's hover.

gd (and CTRL-]) on a procedure, function or view (the same name as K's)
opens its definition from the server in a `.sql` buffer of its own, as
SSMS's Modify: on the query's own connection and database, named for the
object (`dbo.[My proc]` is `dbo.My proc.sql`) beside the query, not yet
written. The new buffer has a session of its own, which starts in the
line's database with the server's search path, so the text names where it
came from: SQL Server's (`object_definition`) starts `USE [db]` and `GO`
with the database the query's session was in (SSMS's Modify writes the
same) and gets `CREATE OR ALTER` for its `CREATE`, so F5 in it applies an
edit there; PostgreSQL's `pg_get_functiondef` names the schema and is
`CREATE OR REPLACE` already, and a view gets `CREATE OR REPLACE VIEW
schema.name AS` before `pg_get_viewdef`; both start with a
`set_config('search_path', …)` of the query's session's path, since a
view's (or a `BEGIN ATOMIC`) body names its tables as that session saw
them (`SET` cannot give back an empty path; F5 shows its one row). The buffer is checked in the
query's dialect, whatever its folder's connection. A buffer or file of
that name already there is opened as it is, not replaced. A name the
server has no text for (a table, an overloaded PostgreSQL function, an
encrypted procedure, a materialized view) says so; the results are left
as they were, and Enter on an error in them still goes to the query.

An open transaction (the server's word: TDS's ENVCHANGE, Postgres's
ReadyForQuery `T` or `E`) shows as `TRAN` after the connection on the
status line, and `:Connect` (and the picker), `:Disconnect` and quitting
the editor (`:q`, `:wq`, `:x`, the close button) refuse with a message
until a COMMIT or ROLLBACK ends it; `:q!` quits and the server rolls it
back (Davy, 2026-12-06: SSMS asks before a query window with one closes;
Vim's E37 refuses). A Postgres plan's own `BEGIN` is not one, up to the
answer to its `ROLLBACK`. Nor is one a `:Compare` run leaves open: F5 in
the query cannot reach a comparison's sessions, so a guard there could
only refuse; they are the comparison's, and `:Disconnect`, quitting and
the next `:Compare` with other names, or the same after their lines in
the connections file changed, end them, the server rolling back
(a comparison is for reading: SSMS has none to copy).

A line of the file that cannot be read (its second word none of the five, a
word missing, `pass =` with a space) comes after the connections in the
picker and the explorer as `Line 3: ` and why, never what is in it, since
it may hold a password; `:Connect` with its name says the same (Davy,
2026-12-29: his `ora` for `oracle` showed nothing anywhere).

`:Connect` alone opens the connections picker, as drawn in the Connect
design (Davy, 2026-12-18: SSMS's Connect dialog and pgAdmin's tree as
the baseline). Under Recent come the five connections logged in to last,
each once, with the time since; the file `$XDG_STATE_HOME/homeros/sql-recent`
(`~/.local/state`) keeps them, with each server's version, across runs.
Then the file's lines, under `Connections` and under each `# group NAME`
line's heading. A line shows its host, its kind and the version its last
login gave (LOGINACK's, `server_version`), or `password needed`; a
`color=` word (red, peach, green, blue, mauve: SSMS's custom colour for a
connection) puts a dot of that colour before it and the line's name on a
pill of it in the status line. Under each server whose catalog has been
read come three of its databases as `name/db` and `└ N more (Tab)`: Tab on
the server lists them all (on Edit, Save or Use it does nothing), reading them first if need be; a typed prompt
matches all of them and hides the headings, which the cursor skips. A
connection a buffer is logged in on is marked ✓. Picking a server alone
reads its databases on a connection of its own, and the picker opens again
with them, or with the read's error and its fix, unless a key or another
`:Connect` (a password prompt's) comes first or the terminal is open
(`design/specs/SqlCat.tla`). The databases come with the catalog's
one query (rows with schema `''`), so a later client adds its own
listing there. The buffer's status line shows its connection, marked ✓ while
logged in. A buffer looks its folder's connection up once, so a `dir` line
added later shows from its next F5 or `:Connect`.

`trust` accepts the server's own (self-signed) certificate; for PostgreSQL it
also goes on in plain text when the server has no TLS (libpq's
`sslmode=prefer`, pgAdmin's default). Without it a server without TLS is
refused, so a relay that answers that it has none cannot read the
connection. SCRAM sends no password, but its exchange in plain text can be
guessed offline. `pass=` comes
last and takes the rest of the line, so a password may hold spaces; in the
file's buffer it shows as three dots, except on the cursor's line (Neovim's
conceal, concealcursor empty). A SQL Server line with a user and no
`pass=` asks for the password on the message line at `:Connect`, a dot
for each character typed: it is kept for this run only, never written,
and a failed login forgets it; the file's mode rule is for its own
`pass=` only. A login that fails, from F5 or from the picker, names the
fix after the server's words: `trust` for a certificate not trusted, the
host for one that does not resolve, the user and `pass=` for a refused
login.

`:Use db` connects the buffer to db on its server (`:Connect name/db`);
`:Use` alone lists the server's databases to pick one, reading them first
if need be (SSMS's database box). A file that
holds a password must be readable by its owner only (`chmod 600`), libpq's
rule for `~/.pgpass`. Otherwise the run is refused.

F8 opens the object explorer, docked on the left as SSMS's Object
Explorer (Davy, 2026-12-18: "docked left"; the explorer design): a
read-only buffer, one line a node, the file's servers under their group
headings with host, kind and version, the line's `color=` on the name.
`l` (and Enter) opens a node, `h` closes it or goes to its parent, Enter on
an open node closes it; `/`, `j`, `k`, `G` are Vim's, and these keys are
the explorer's in Normal mode only. F8 from Insert or Visual mode ends it
first, as Esc does. A server holds Databases; SQL Server's databases come
with the four system ones in `System databases`, first (counted in
Databases), and a database holds Tables, Views, Procedures and Functions,
counted, its own objects as `schema.name` (`sys.objects`, not
`is_ms_shipped`); PostgreSQL's (`datallowconn`, no templates) hold their
schemas (not `pg_*` or `information_schema`), each holding the same four
folders (`relkind` r p, v m; `prokind` p, f). A folder with nothing in it
shows `(0)` and does not open. A line break in a name or in the server's
words is drawn as a blank, so each node keeps its one line. Each node's
children are read in the background on a connection of the explorer's
own, one a server (PostgreSQL's one a database: a connection reaches no
other), one read at a time, so a key never waits: `… loading` shows under
an open node until they come. The server's line gets its version from the
first login, the explorer's or a query's. A line without `pass=` asks for
the password as `:Connect` does, kept for the run. A failed read shows
under its node with `✗`, the server's words in the error face and the fix
(`l` reads it again); a server that is down fails only its own nodes.

`R` reads a node again at once: a folder or database keeps its count
until the answer gives the new one, and the nodes open below it open
again as they come (pgAdmin's Refresh); the cursor stays on the node `R` was pressed on, on its folder while that is read, unless it was moved meanwhile. On an object it reads the
object's folder, on `System databases` the databases, on a server the
connections file and then its databases, on a group heading the file. An
`R` on a node whose connection is logging in, or is reading that node,
closes the connection and dials again, so an answer asked before the `R`
is never shown and a server that never answers can be tried again.
Ctrl-C (or Alt+Break) in the explorer ends every read under way, each
node saying `✗ sql: cancelled (R reads again)`; with none under way it is
Vim's. `design/specs/SqlExplore.tla`: Fresh, Ends (on a server that
answers), Stops (Ctrl-C), with a server that never answers in the model;
three broken variants fail.

F8 in the explorer closes it and goes back to the window it came from
(when it is the only window it says so and stays); elsewhere it goes to
the explorer. Each F8 that opens it reads the connections file again: a
server whose line is as it was keeps its tree and its connections, open
where it was (for the run); one whose line changed or went loses them.
Measured, each with its frame drawn
(core_draw): 10,000 tables in one folder open in 3.0 to 5.0 ms (the
median of 5, over runs on a shared machine; under ASan; `G` to the last
0.4 to 0.6 ms; under Wine 1.0 to 1.5 ms):
tests/test_sql_explore.c.

Each node has an icon (Davy, 2026-12-21: "good informative icons in the
object explorer"), a Nerd Font glyph as oil's column has, in a colour of
its kind: the server's product (SQL Server a blue database cylinder, as
Davy chose; PostgreSQL its elephant, Oracle a red letter O (his pick) and
Db2 for i a green server, as Davy asked for one each on 2026-12-23: the
font has no Db2 logo, and its Oracle one is a word too small to read), a
folder shut or open, the system databases' folder, a database, a
schema, and a table, view, procedure or function. Drawing them costs
about 1.4 ms more on 10,000 tables (5.3 to 5.4 ms against 3.9 to 4.1 ms
on main, the medians of three alternating runs of 5, under ASan).

F5 on a selection in the explorer (Davy, 2026-12-21: "Starting a compare
from the explorer"; select with V, then F5, his pick) runs `:Compare` on
the query in the window F8 came from: one connection for each server and
database the selected lines are on (a folder or object counts as its
database, a server's own lines as the server), each once, headings none.
`:Compare` splits its names at blanks, so a database whose name holds a
blank cannot be compared this way yet.

Ctrl-N in the explorer is SSMS's New Query (Davy, 2026-12-21: "I want a
key for new query"): a new `SQLQueryN.sql` (the first N with no buffer
or file of that name, written only by `:w`, as SSMS's) opens in the
window F8 came from, connected as `:Connect` connects to the server
under the cursor and, on a database or below one, that database. When
F8 came from results, or the explorer is the only window, it opens in a
split beside that window, so the results stay shown. On a group
heading it says to put the cursor on a server.

On an object in the explorer (the SQL plan's PR 3, "script a
procedure": Davy, 2026-12-18), each SSMS menu item Davy uses is one
key, each in a query buffer of its own on the object's database, opened
as Ctrl-N opens one. Enter on a table or view is Select Top 1000 Rows:
`SELECT TOP (1000) * FROM [dbo].[t];` (PostgreSQL's `LIMIT 1000`), run
at once, its results below. K describes it as K on its name in a query
does (sp_help; PostgreSQL's in sp_help's sets, for tables and views as
psql's `\d`: on a function or procedure K says gd shows its definition).
gd on a view, procedure
or function is Modify: a buffer named for it, as gd in a query names
one, whose text becomes the definition the server holds, with `USE`
(PostgreSQL: its search path) first and `CREATE OR ALTER`; a file of
that name already there is opened and not replaced. When no definition
comes back (the object dropped meanwhile) the buffer goes again and the
window shows what it showed before. Names are quoted as the server
quotes them (quotename, `format('%I')`), and PostgreSQL's functions and
procedures carry their arguments' types (`hx2.g(integer)`, as
`oidvectortypes` writes them: `to_regprocedure` takes no names or
modes), so gd finds one of several of the same name; gd in a query
takes such a name too. A name ending in `)` goes to `to_regprocedure`,
any other to `to_regproc` and `to_regclass`, since before PostgreSQL 16
each raises on text it cannot parse (gd, CALL and DROP measured on 13
and 15). Enter on
a folder, server or database opens or closes it as before; K, gd and s
there say they want an object.

s on an object is SSMS's Script As, its items in a menu (the picker's
select, as code actions): a table's SELECT, INSERT, UPDATE, DELETE and
DROP; a view's CREATE OR ALTER (gd's), SELECT and DROP; a procedure's
CREATE OR ALTER, EXECUTE and DROP; a function's CREATE OR ALTER and
DROP. The server writes each script (its columns, parameters and kind
from its catalog) into a `SQLQueryN.sql` on the object's database, with
`USE` or the search path first, as gd's buffer has; INSERT and UPDATE
leave SSMS's `<name, type,>` places to fill, and leave out identity and
computed (PostgreSQL: generated) columns; EXECUTE gives each parameter
`= NULL` (PostgreSQL: `CALL f(NULL, ...)`, one for each argument, OUT
ones too). Nothing runs until F5. Not yet: y (the quoted name into a
register; registers are keys.c's own), a type's length in SQL Server's
places (`<a, varchar,>`), OUTPUT parameters scripted with a variable,
and SQL Server before 2017 (`string_agg`).
Keeping each object's quoted name costs no measurable time: 10,000
tables open in 4.94 ms against 4.96 ms before (the medians of five
alternating test runs, each the median of 5 opens; ranges 4.68 to 5.33
and 4.63 to 6.51 ms, under ASan).

## The test servers

`tests/test_sql.c` needs SQL Server on 127.0.0.1:1433 with its `sa`
password in `SQL_SA_PASSWORD`, and PostgreSQL on 127.0.0.1:5432 with its
`postgres` password in `SQL_PG_PASSWORD`, and Oracle on 127.0.0.1:1521 with
its service FREEPDB1 and its `system` password in `SQL_ORA_PASSWORD`; without
them it fails and says so.  For a local `make check`:

    export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
    docker run -d --name mssql -e ACCEPT_EULA=Y -e MSSQL_SA_PASSWORD="$SQL_SA_PASSWORD" \
      -p 1433:1433 mcr.microsoft.com/mssql/server:2022-latest
    docker run -d --name pg -e POSTGRES_PASSWORD="$SQL_PG_PASSWORD" -p 5432:5432 postgres:17 \
      -c ssl=on -c ssl_cert_file=/etc/ssl/certs/ssl-cert-snakeoil.pem \
      -c ssl_key_file=/etc/ssl/private/ssl-cert-snakeoil.key
    docker run -d --name ora -e ORACLE_PASSWORD="$SQL_ORA_PASSWORD" -p 1521:1521 \
      gvenzl/oracle-free:23-slim-faststart   # ready at "DATABASE IS READY TO USE!" in its log
    docker run -d --name ch -e CLICKHOUSE_SKIP_USER_SETUP=1 -p 127.0.0.1:8123:8123 clickhouse/clickhouse-server:26.10

The passwords are test servers' only; the clients never read one from a file.

Db2 for i has no container. `./build/san/test_sql run -d` runs a batch on
one, with `SQL_DB2_HOST`, `SQL_DB2_USER`, `SQL_DB2_PASSWORD` and
`SQL_DB2_SCHEMA`, the one schema the batch may touch (`-t` trusts the
server's certificate, `-k MS` cancels MS ms after the query went). CI has
none: there `tests/fuzz_sql_db2.c` checks the reply parser, on replies
recorded from a 7.5 with no name of the machine, its user or its jobs, and
`tests/flow_sql_db2.txt` runs the editor on `tests/db2host.py`, a stand-in
for the host server that checks the login and answers by a table of texts;
the statements it got must be those of `tests/db2host.sql`, which ran on
Db2 for Linux: one that changes runs there again first.
