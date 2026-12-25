# Review of commit 22fa58c5: Enter, K, gd and s on Oracle objects in the explorer

Reviewed on main at 3002ae5f, 2026-12-24, by a Fable 5.2 review thread.
The commit is the merge of PR 289 (Oracle client, reviewed to 2eb68ab1) and
PR 290 (explorer keys, reviewed to 4d595f79). It reached main in train 76
inside PR 294.

## Does an earlier review cover it? No

- `reviews/pr-289.md` ends at 2eb68ab1, `reviews/pr-290.md` at 4d595f79: the
  merge's two parents.
- `reviews/pr-294.md` line 4: "The PR's own diff: 22fa58c5..8b450bf1". It
  starts where this commit ends.
- `reviews/pr-309.md` (icons, Db2 split) does not read these lines.

So the 84 lines of `git show --remerge-diff 22fa58c5` in `src/sql/sql.c`,
`tests/test_sql_explore.c`, `tests/plants/sql.txt` and `src/sql/README.md`
had no review. The rest of the remerge diff is conflict resolution in the
status tables and plant lists; `make trace` passes on main.

## Verdict: stays on main, two fixes owed

Nothing here runs a changing statement by itself: Enter runs a SELECT, K
reads the catalog, gd and s open a text that F5 would run. The two findings
below put a wrong text in front of Davy, so they should be fixed in the next
SQL PR. No revert.

## What I ran

Servers: SQL Server 2022, PostgreSQL 17, Oracle 23.26 Free (the README's
images, in docker). All numbers **measured**, one run each unless said.

- `tests/test_sql_explore` on main: passes, 2 runs (28 s each).
- 65 key presses on objects of my own (`setup.sql`), through the test's
  own harness (`probe.inc`, `run.sh`): 22 in `cases-first.inc`, 11 in
  `cases-capture.inc`, 18 in `cases-names.inc`, and as an ordinary user 8
  on another schema's objects (`cases-user-other.inc`) and 6 on its own
  (`cases-user.inc`). Outputs: `first.out`, `capture.out`.
- The author's 10 plants (tests/plants/sql.txt lines 741 to 750): 10 of 10
  caught, each by the check it names (`plants.out`).
- 15 plants of my own (`plants.txt`): 9 caught, 6 not (finding 3; one of the
  6, r21, is PR 289's line and is left out there).
- `make dupes stack trace` on main: pass. `mcdc` does not cover `sql.c`.
- Not run: the Windows half (`src/sql/check.sh`), fuzzers, Oracle 18c, 21c
  and 12.1 (the `data_level = 0` test in EXECUTE's arguments only matters
  before 18c: **hypothesis**). Train 76's CI ran the whole check and every
  plant on the merged tree.

## Findings

### 1. An object in the login schema named like the browsed schema takes K, gd and every script (fix)

`ORA_ID` finds the object with `DBMS_UTILITY.NAME_RESOLVE('"RVX"."T1"', c, …)`.
That resolver first reads the first part as an object of the current
schema. With a package `RVX` in the login schema (`capture.sql`:
`create package system.rvx …`, logged in as system), on schema RVX's
objects (`capture.out`, 1 run, 11 presses):

- gd on table `T1`, procedure `P0` and function `F0` opens
  `CREATE OR REPLACE … PACKAGE "SYSTEM"."RVX"`.
- s, DROP on table `T1` writes `DROP PACKAGE "RVX"."T1";`, on `P0`
  `DROP PACKAGE "RVX"."P0";`.
- s, SELECT on `T1` writes `SELECT ` and an empty column list (ORA-00936
  when run).
- s, EXECUTE on function `F0` writes a `BEGIN … END;` block, the
  procedure's form.
- K on `T1` describes `SYSTEM.RVX, PACKAGE`.
- Enter is right (`SELECT * FROM "RVX"."T1"` returns the table's rows):
  SQL itself reads the name as schema and table, so the resolver and the
  server disagree.

The explorer knows the owner and the name exactly (it listed them from
`all_objects`), and `ask()` already cuts them into `\2` and `\3` for Db2
for i, with the folder in `\4`. Looking the object up by owner, name and
kind there would need no resolver. In a query buffer (PR 289's K and gd)
the same resolver runs, so `rvx.t1` typed there goes to the package too
(**hypothesis**: same macro, not run).

How likely: it takes a table, package, procedure, function, type or
synonym in the login schema with the name of another schema. A package
named for the schema it wraps is a common habit.

### 2. gd and s's CREATE on a materialized view give its table's CREATE TABLE (fix)

`create materialized view rvx.mv1 as select a from rvx.t1`. The explorer
lists `MV1` under Views and, PR 289's listing, under Tables too.
gd on `MV1` under Views (`first.out`):

```
ALTER SESSION SET CURRENT_SCHEMA = "SYSTEM";

  CREATE TABLE "RVX"."MV1"
   (	"A" NUMBER,
	 PRIMARY KEY ("A")
```

The query of the view is nowhere. A materialized view has two rows in
`all_objects` (TABLE and MATERIALIZED VIEW); the resolver returns the
TABLE's number and `ddl` asks `GET_DDL('TABLE', …)`. DROP is right
(`DROP MATERIALIZED VIEW`, the `MIN(object_type)`), so the scripts
disagree with each other. s, INSERT is offered for it under Tables.

### 3. Tests: 5 of my plants pass the test (fix with 1 and 2)

| plant | what it breaks | why the test passes |
|---|---|---|
| r1 | DROP's `object_type IN (…)` filter removed | no object in the test shares its name with an index, a trigger or a body; the author's plant on this line (`MAX … ' BODY'`) breaks every DROP instead |
| r2 | `hidden_column = 'NO'` removed | no invisible column in the test |
| r8 | Oracle package's menu "06" made "056" (EXECUTE offered) | the menus' items are never read, only picked from |
| r9 | Oracle view's menu "016" made "0126" (INSERT offered) | same |
| r3 | `ORDER BY column_id` removed | the server returned the order anyway; perhaps no test can catch it |

A table `t1` with an index `t1`, a package with a body, a trigger named as
a procedure (my `setup.sql` has all three, and main is right on them) and
an invisible column would catch r1 and r2. The SQL Server part of the test
has the same hole for the menus (PR 290's), so one check of the menu's
items covers both.

### 4. Small

- A table whose only column is an identity: s, INSERT writes
  `INSERT INTO "RVX"."ONLYID" ()` / `VALUES ();`, s, UPDATE `SET ` and
  nothing. Neither parses. Not offering them, or the "no definition"
  message, would be right.
- A function with an OUT parameter: s, EXECUTE writes
  `SELECT "RVX"."FOUT"("A" => <A, NUMBER,>, …) FROM dual;`, which cannot
  run in SQL once filled in (ORA-06572). A block with a variable would.
- No end-to-end flow presses a key on an Oracle object
  (`tests/flow_sql_ora.txt` opens the tree only). The path is the one
  `flow_sql.txt` drives for SQL Server, so I do not ask for one.

## What is right

- Names: 128-byte names, `"a.b"`, `"a/b c"`, a view `"v w"`, a column
  `"x'y"`, schema `h'x` (the test's), mixed case: Enter, K, gd, SELECT,
  DROP all right (11 presses).
- A table of 200 columns with 100-byte names (20 KB of column list, past
  VARCHAR2's 4,000): SELECT and INSERT whole, SELECT runs.
- Same name in another name space: table `T1` with index `T1`, procedure
  `P0` with trigger `P0`, package `K2` with its body: DROP TABLE,
  DROP PROCEDURE, DROP PACKAGE; gd on `K2` gives specification and body.
- Invisible column left out of SELECT, INSERT and UPDATE; identity and
  virtual columns left out of INSERT and UPDATE (plants r19a, r19b caught).
- IN OUT parameter a place to fill, a quoted parameter name `"b c"`
  quoted, a procedure without parameters `"RVX"."P0"();`, a function
  without `SELECT "RVX"."F0"() FROM dual;` (runs, 7).
- An ordinary user (CREATE SESSION and its own objects): all keys on its
  own objects; on another schema's table and procedure gd says
  `ORA-31603`, which is DBMS_METADATA's own answer without
  SELECT_CATALOG_ROLE, and leaves no buffer behind.
- `xwhere`: an Oracle query is on `ora`, not `ora/RVX`; `t[NAME + 48]`
  holds the longest statement (43 bytes around a name of at most 261).
- The README's sentence on the keys says what the code does.

## To rerun

`reviews/commit-22fa58c5-repro/`: start the three servers as
`src/sql/README.md` says, with the passwords exported from `/tmp/pw.env`;
run `setup.sql` as system; copy a `cases-*.inc` to `cases.inc` beside
`run.sh` and run `run.sh <checkout>` (`RV_USER=rvu RV_PW=…` for
the two user files). `capture.sql` first for `cases-capture.inc`, and drop
that package after. `python3 plants.py <checkout> out < plants.txt` runs
the plants on `test_sql_explore` alone, 40 s each.
