/* SQL buffers (package 22, src/sql/): SSMS's query window over the
   editor.  A .sql buffer gets its connection from the connections file
   ($XDG_CONFIG_HOME/homeros/sql; src/sql/README.md): the longest "dir"
   line whose folder holds the file names it, and :Connect names another
   (Davy, 2026-11-22).  Results go, as SSMS's grid (columns as wide as the
   names and the first 500 rows, capped at 40 cells), to a results buffer:
   where another frame shows it, there, else in a split below the query
   (Davy, 2026-11-23 and 2026-12-06).  Messages show as they arrive under
   a "── Messages ──" rule after each grid; one that arrives while a set
   is open waits until the set ends.  SPC r opens and closes the split. */
#ifndef SQL_H
#define SQL_H
struct Editor;
struct Buf;

/* F5 runs the selection or, with none, the whole buffer (SSMS; GO splits
   SQL Server scripts as sqlcmd does); Alt+Break, or Ctrl-C while it
   runs, cancels the run.  Enter on an error's line in the results jumps
   to the query line it names (SSMS's double-click on the error).  K in
   Normal mode describes the object the cursor is on, or the selection, in
   the results (SSMS's Alt+F1: sp_help; on PostgreSQL its sets from the
   catalog).  F8 anywhere opens the object explorer docked left, goes to
   it, or in it closes it; there l, h, Enter and R open, close and read
   its nodes again (SSMS's Object Explorer).  Otherwise only in a .sql
   buffer or its results: 1 taken, 0 not. */
int  sql_key(struct Editor *e, int key);
/* gd (and CTRL-]) in a .sql buffer: the procedure, function or view the
   cursor is on, its definition from the server opened in a .sql buffer of
   its own named for it, on the query's connection (SSMS's Modify, as
   CREATE OR ALTER).  1 taken, 0 not a .sql buffer in Normal mode. */
int  sql_def(struct Editor *e);
/* SPC r: the current SQL buffer's results split opens or closes.  0 ok,
   -1 msg set. */
int  sql_results(struct Editor *e);
/* SPC l (actual 0): the estimated plan of the selection or, with none, the
   whole buffer, nothing run (SSMS's Ctrl+L), into the results as a tree,
   one operator a line.  SPC L (actual 1): every later F5 also brings back
   the actual plan, again to turn it off (SSMS's Ctrl+M).  Only in a SQL
   buffer or its results.  0 ok, -1 msg set. */
int  sql_plan(struct Editor *e, int actual);
/* SPC m r (why ""): the rows after each step of the statement under the
   cursor, beside its lines (Buf.eol): each JOIN, each condition of WHERE,
   GROUP BY and HAVING, in each of its SELECTs; again, or a change to the
   text, takes them away.  :Why condition (SPC m w): the same for the rows
   the condition holds for (o.id = 3), to see where one is lost.  Only a
   SELECT that counts goes to the server, on the query's connection (it sees
   its temp tables); refused while SQL Server has a transaction open.  0 ok,
   -1 msg set. */
int  sql_count(struct Editor *e, const char *why);
/* SPC m p: what the UPDATE or DELETE under the cursor would do, in the
   results: each row its FROM and WHERE find, each column it sets now and
   new, and with a join how often the row is matched (matches; more than
   once, and the server picks one of the new values).  A SELECT only: no
   triggers, no constraints, a value before it becomes the column's type.
   Refused as sql_count is.  0 ok, -1 msg set. */
int  sql_preview(struct Editor *e);
/* SPC m s: is the statement under the cursor still the query its file has
   (the statement of the same number there), or are the two selected ones
   the same: both on 300 tiny made-up databases that keep the tables' keys
   and NOT NULLs, then on the data there is.  Their rows in any order; what
   differs goes to the results.  Finding none is no proof.  SQL Server and
   PostgreSQL; refused with a transaction open.  0 ok, -1 msg set. */
int  sql_same(struct Editor *e);
/* :Connect name, or name/db (that connection with database db): the
   current buffer's connection; a connections-file line whose database is
   - is the server alone, logged in to its default database (master;
   Postgres's postgres).  No name opens the connections picker (tools_pick
   PICK_SQL).  0 ok, -1 msg set. */
int  sql_connect(struct Editor *e, const char *name);
/* :Use db: the current buffer's connection's server, with database db
   (sql_connect name/db); no db lists the server's databases to pick one
   (tools_select), read first if need be (SSMS's database box, Davy
   2026-12-18).  0 ok, -1 msg set. */
int  sql_use(struct Editor *e, const char *db);
/* The connections picker's i-th item (0 first), NULL past the last, with
   its *detail (host, kind and version, or "password needed"; a recent's
   time ago) and its *face (the dot's, from its line's color=; FACE_NONE
   none; -1 a heading, which Enter skips and a typed prompt hides; -2 a
   database past its server's first three, shown only to a prompt).
   "Recent" first (the last five logged in, kept in the state file), then
   each connection in the connections file under its "# group NAME"
   heading, followed by name/db for three of its server's databases once
   read (with its catalog, at a login, in the background; picking a
   server alone logs in to read it, and the picker opens again when it
   arrives) and "N more (Tab)".  A live one (a buffer's session logged in
   on it) ends in its mark, " ✓".  Then "Save HOST as a connection"
   for a host :Connect took, "Use NAME for FOLDER" (a dir line for the
   buffer's folder), and "Edit connections" (opens the file).  Enter
   calls sql_connect with a connection, which cuts that mark, or does the
   action (Davy, 2026-11-28: a connection picker, which one is live, a
   server's databases; 2026-12-06: connections managed here; 2026-12-18:
   the Connect design, recent first, groups, colours, Tab). */
const char *sql_pick(struct Editor *e, int i, const char **detail, int *face);
/* Tab on the picker's item name: all of its server's databases listed,
   read first if need be.  0 relist now, 1 the picker opens again once they
   are read (or the read fails, msg set), -1 msg set. */
int  sql_expand(struct Editor *e, const char *name);
/* b's connection for its status line, as name/db, marked as sql_pick's
   while live, and TRAN after it while a transaction is open; NULL for a buffer that is not SQL or has none yet.  No
   allocation after b's first call, which reads the connections file once. */
const char *sql_status(struct Editor *e, const struct Buf *b);
/* b's connection's name for its session (session.h), "" none; and b given the
   connection of that name again, neither logged in nor asked for a password:
   one that is not in the file now, or lacks its password, leaves b its
   folder's. */
const char *sql_name(const struct Buf *b);
void sql_named(struct Editor *e, const struct Buf *b, const char *name);
/* b's connection's colour (color= on its line): the face its name is drawn
   on in the status line as a pill, and *dot the face of the pill's ends;
   FACE_NONE both without one (SSMS's custom colour, Davy 2026-12-18). */
int  sql_face(struct Editor *e, const struct Buf *b, int *dot);
/* :Disconnect: the current SQL buffer's session ends (the server drops its
   temp tables and rolls back an open transaction, as when an SSMS query
   window closes); the next F5 logs in again; refused, msg set, while a
   transaction is open (COMMIT or ROLLBACK it first).  0 ok, -1 msg set. */
int  sql_disconnect(struct Editor *e);
/* Before the editor quits (core's quit_check, after E37 and E162): 1 with
   the message set when a SQL buffer's session holds an open transaction
   (SSMS asks before a query window with one closes; Vim's E37 refuses),
   so :q, :wq, :x and the close button keep it; :q! goes on, and the
   server rolls it back.  0 when none. */
int  sql_txn(struct Editor *e);
/* :Compare name name ...: the current SQL buffer's selection, or the
   whole buffer, run on each connection named (as :Connect takes them,
   separated by spaces), each one's results in a buffer of its own, side
   by side, their columns as wide as the widest across them so the grids
   line up row for row (Davy, 2026-12-06: the same interface view across
   databases).  Two names at least.  0 ok, -1 msg set. */
int  sql_compare(struct Editor *e, const char *names);
/* A name a server knows.  kind: T table, V view, F function that gives
   rows, S one that gives a value, P procedure, Y synonym (type: what it
   stands for), Q sequence, U type, G Oracle package (its routines have its
   name as schema), D database, H a schema its bare names are looked up in,
   B a function of the server's own (f: one that gives rows), K a word of
   ClickHouse's (thread 0's, agreed 2026-12-28); schema: "" for D, H, B and
   K.  part: NULL for the object itself, else a column (pkind c) or
   parameter (p) of it.  type: the part's or the value's, as the server
   writes it. */
typedef struct { char kind, pkind; const char *schema, *name, *part, *type; } SqlName;
/* The names on b's connection (SSMS's IntelliSense cache), for
   completion: with name NULL fn gets each object once, else the objects
   named name in any schema (ASCII case ignored), each followed by its parts
   in their order.  db: another database of that SQL Server ("" b's own).
   Read when a buffer on b's connection is first shown (another database:
   when first asked for), with a login of its own nobody asked for (Davy,
   2026-12-25), in the background, and again at a session's login if that
   failed.  Read again after a run that creates, alters or drops something
   and after R in the explorer (Davy, 2026-12-23), the names before it
   served until then, also when that read fails.  Returns how many fn got;
   -1 while the first read is on its way; no message. */
int  sql_catalog(struct Editor *e, const struct Buf *b, const char *db, const char *name, void (*fn)(void *ctx, const SqlName *n), void *ctx);
/* main's first call.  "PROGRAM --sql-host HOST INSTANCE", the child
   sql_catalog's login waits for: 0 when the server's name, and the named
   instance's port ("" none), are found, else 1 and why not on stdout; it
   waits in place, as the editor must not.  Any other command line: -1, and
   only a program that got it here starts that child (another would start
   itself without end). */
int  sql_host(int argc, char **argv);
/* :Declare @name type = value: the current SQL buffer's value for @name,
   put as "DECLARE @name type = value;" before every run that uses @name
   without declaring it (DataGrip's parameter prompt; Davy, 2026-11-27: a
   selected SELECT that feeds an INSERT needs no DECLARE pasted above
   it).  With no "type = value" it forgets @name, and with no argument it
   lists the buffer's.  F5 on a run with an undeclared @name types
   ":Declare @name " (with its type and value when the file declares it
   elsewhere) through keys_feed, as the user would, and Enter runs the
   waiting F5.  0 ok, -1 msg set. */
int  sql_declare(struct Editor *e, const char *arg);
/* The SQL dialect of the .sql buffer holding t, by its connection's kind
   (:Connect's for that buffer, else its folder's dir line): 'p' for a pg
   line, 'd' for a db2 line, 'o' for an oracle line, 'c' for a
   clickhouse line, 't' for an mssql line (T-SQL), 0 for a text no SQL
   buffer holds or one with no connection.  The formatter and linter
   (sqlfmt.h) read it: a
   connection's dialect wins over a bombus.toml's.  A db2 line gives only
   the dialect: Db2 for i runs no queries yet.  No allocation. */
struct Text;
int  sql_dialect(const struct Text *t);
#endif
