/* requirements (design/FEATURES.md): F6.1, F5.3 */
/* SQL source blocks in an Org note (sql.h, org.h) against the test servers
   (see test_sql.c): F5 runs the block the cursor is in on the connection it
   names or the folder's, and its answer goes under it: a table, messages, a
   drawer of both; the header arguments kept or refused; the note edited
   while the server works; what org_src and org_result do themselves is
   test_org.c's, against Org. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"

static Editor e;
static char T[1 << 21];

static int ended;
static void last(void) { if (!ended) fprintf(stderr, "message: %s\nlast text read, its end:\n%s\n", e.msg, T + (strlen(T) > 3000 ? strlen(T) - 3000 : 0)); }

static const char *text(const Buf *b) { return T[text_read(b->text, 0, T, sizeof T - 1)] = 0, T; }

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600));
}

/* the loop until b's text holds s (typing clears the message) */
static int holds(const Buf *b, const char *s)
{
	for (int i = 0; i < 1500 && !strstr(text(b), s); i++) loop_once(10);
	return strstr(T, s) != NULL;
}

static void note(const char *s) { core_buf_fill(&e, e.buf, s, strlen(s), 0); }

static int f5(size_t line)   /* on line, from 0 */
{
	core_goto(&e, line, 0), e.msg[0] = 0;
	return sql_key(&e, KEY_F5);
}

/* the loop until the message holds s: the note's text */
static const char *until(const char *s)
{
	for (int i = 0; i < 1500 && !strstr(e.msg, s); i++) loop_once(10);
	if (!strstr(e.msg, s)) fprintf(stderr, "want: %s\n", s);
	return text(e.buf);
}

/* F5 on line of note s: the note after it is s and then want */
static int gives(const char *s, size_t line, const char *msg, const char *want)
{
	size_t n = strlen(s);
	note(s);
	return f5(line) == 1 && !strncmp(until(msg), s, n) && !strcmp(T + n, want);
}

static int says(const char *s, size_t line, const char *msg)   /* refused at once, the note as it was */
{
	note(s);
	return f5(line) == 1 && strstr(e.msg, msg) && !strcmp(text(e.buf), s);
}

static const char *results(void)   /* the split's */
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	return w ? text(w->buf) : "";
}

#define B "#+begin_src sql"
#define E_ "#+end_src\n"
#define R "\n#+RESULTS:\n"

int main(void)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD");
	if (!sa || !pg) { fprintf(stderr, "test_sql_note: SQL_SA_PASSWORD and SQL_PG_PASSWORD: start the test servers as src/sql/README.md says\n"); return 1; }
	char dir[] = "/tmp/sql_noteXXXXXX", f[4096];
	atexit(last);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\nbad pg 127.0.0.1 postgres postgres trust pass=x\ndir %s ms\n", sa, pg, dir);
	put("homeros/sql", f), put("n.org", "");
	CHECK(!core_open(&e, "n.org") && !sql_status(&e, e.buf));

	/* one set and nothing said but its count: a table; messages: ": " lines;
	   both, or two sets: a drawer; nothing at all: SSMS's words */
	CHECK(gives(B "\nselect 1 as n, 'a|b\\' as t union all select 22, null\n" E_, 1, "done \xc2\xb7 2 rows", R "|  n | t          |\n|----+------------|\n|  1 | a\\vert{}b\\ |\n| 22 | NULL       |\n"));
	CHECK(strstr(e.msg, " \xc2\xb7 ms") && !strcmp(sql_status(&e, e.buf), "ms \xe2\x9c\x93"));
	const char *drawer = R ":results:\n| a |\n|---|\n| 1 |\n\n| b |\n|---|\n| 3 |\n| 4 |\n: hi\n: (2 rows affected)\n:end:\n";
	CHECK(gives(B "\nselect 1 as a\ncreate table #t (b int)\ngo\nset nocount on\ninsert #t values (3), (4)\nset nocount off\nselect b from #t order by b\nprint 'hi'\nupdate #t set b = b\n" E_, 1, "done \xc2\xb7 3 rows", drawer));
	CHECK(f5(1) == 1 && strstr(until("errors"), "There is already an object named '#t'"));   /* one session: #t is there still */
	CHECK(gives(B "\ndrop table #t\n" E_, 1, "done \xc2\xb7 0 rows", R ": Commands completed successfully.\n"));
	CHECK(gives(B "\nselect 1/0 as x\n" E_, 1, "errors", R ":results:\n| x |\n|---|\n: Msg 8134, Level 16, State 1, Line 1\n: Divide by zero error encountered.\n:end:\n"));
	/* run again: replaced, not added; what follows stays; u takes the
	   answer back; the body's escaped lines run without their comma */
	note(B "\nselect '\n,* x' as v\n" E_ "\n#+RESULTS:\n: old\n\nafter\n");
	CHECK(f5(1) == 1 && !strcmp(until("done"), B "\nselect '\n,* x' as v\n" E_ "\n#+RESULTS:\n| v     |\n|-------|\n| \\n* x |\n\nafter\n"));
	keys_feed(&e, 'u', 0);
	CHECK(strstr(text(e.buf), ": old\n\nafter\n"));
	/* the first 1000 rows, and how many there were; a megabyte of wide ones */
	note(B "\nselect top 1001 row_number() over (order by (select 1)) as i from sys.all_objects\n" E_);
	CHECK(f5(1) == 1 && strstr(until("done \xc2\xb7 1001 rows"), "\n| 1000 |\n: (1001 rows, the first 1000 of them here)\n:end:\n"));
	note(B "\nselect top 900 replicate(cast('x' as varchar(max)), 9000) as w from sys.all_objects\n" E_);
	CHECK(f5(1) == 1 && strstr(until("done \xc2\xb7 900 rows"), "\n: (900 rows, the first 117 of them here)\n:end:\n"));

	/* PostgreSQL, named by Org's :dbconnection or by :dbbliss, in the file,
	   a headline's drawer or on the block; the nearest wins */
#define PG "#+PROPERTY: header-args:sql :dbbliss pg\n"
	CHECK(gives(PG B "\nselect 1 as a, null as b; select 'x' as c\n" E_, 1, "done \xc2\xb7 2 rows \xc2\xb7 ", R ":results:\n| a | b    |\n|---+------|\n| 1 | NULL |\n\n| c |\n|---|\n| x |\n:end:\n") && strstr(e.msg, "pg"));
	CHECK(!strcmp(sql_status(&e, e.buf), "pg \xe2\x9c\x93"));
	CHECK(gives("* h\n:PROPERTIES:\n:header-args: :dbconnection pg\n:END:\n" B "\nselect 1/0\n" E_, 5, "errors", R ": ERROR 22012: division by zero\n"));
	CHECK(gives(PG B " :dbconnection ms :eval yes :results replace\nselect @@version as v where 1 = 0\n" E_, 2, "done", R "| v |\n|---|\n"));
	CHECK(says(B " :dbconnection nobody\nselect 1\n" E_, 1, "nobody"));
	/* what cannot be logged in to leaves the note, and its old answer */
	const char *s = B " :dbconnection bad\nselect 1\n" E_ "\n#+RESULTS:\n: old\n";
	note(s);
	CHECK(f5(1) == 1 && !strcmp(until("password authentication failed"), s) && strstr(e.msg, "Check the user and pass="));
	char *x = strstr(f, "pass=x");   /* its line put right: read again */
	snprintf(x, sizeof f - (size_t)(x - f), "pass=%s\ndir %s ms\n", pg, dir), put("homeros/sql", f);
	CHECK(f5(1) == 1 && strstr(until("done"), "\n#+RESULTS:\n| ?column? |\n"));

	/* refused, never passed over; the last of a key counts */
	CHECK(gives(B " :eval no :eval never-export\nselect 1 as a\n" E_, 1, "done", R "| a |\n|---|\n| 1 |\n"));
	CHECK(says(B " :eval no\nselect 1\n" E_, 1, ":eval no") && says(B " :eval never\nselect 1\n" E_, 1, ":eval never"));
	CHECK(says(B " :var x=1\nselect $x\n" E_, 1, ":var") && says(B " :dbhost prod\nselect 1\n" E_, 1, ":dbhost") && says(B " :noweb yes\nselect 1\n" E_, 1, ":noweb"));
	CHECK(says(B " :results append\nselect 1\n" E_, 1, "append"));
	CHECK(says("text\n" B "\nselect 1\n" E_, 0, "no sql source block here") && says("#+begin_src c\nint x;\n" E_, 1, "no sql source block here"));
	CHECK(says("#+begin_src sql-and-a-long-name\nselect 1\n" E_, 1, "no sql source block here"));
	CHECK(says("* h\n\n" B "\nselect 1\nselect '\xff'\n" E_, 4, "line 5 has the byte FF"));
	note(B "\nselect 1\n" E_), core_goto(&e, 1, 0), keys_visual(&e, 'V', 1), *e.msg = 0;
	CHECK(sql_key(&e, KEY_F5) == 1 && strstr(e.msg, "not a selection"));
	keys_feed(&e, KEY_ESC, 0);

	/* :results silent: the results split; Enter on an error goes to the
	   note's line, below what is above the block */
	CHECK(!*results());
	note("* h\n\n" B " :results silent\nselect 1 as a\nselect 1/0\n" E_);
	CHECK(f5(4) == 1);
	for (int i = 0; i < 1500 && !strstr(results(), "Completion time"); i++) loop_once(10);
	const char *m = strstr(results(), "Msg 8134");
	CHECK(m && !core_win_goto(&e, 'w', 2));
	core_goto(&e, text_line_of(e.buf->text, (size_t)(m - T)), 0);
	CHECK(sql_key(&e, KEY_ENTER) == 1 && !e.buf->nonumber && e.win->line == 4 && strstr(text(e.buf), E_) && !strstr(T, "RESULTS"));
	CHECK(!core_win_goto(&e, 'w', 2) && !core_close(&e, 0));

	/* :Declare's values are the note's, on every connection it names */
	note(B " :dbconnection ms\nselect @v as v\n" E_);
	CHECK(f5(1) == 1 && e.mode == MODE_CMDLINE && !strcmp(e.cmd, "Declare @v "));
	for (const char *k = "int = 7"; *k; k++) keys_feed(&e, *k, 1);
	keys_feed(&e, KEY_ENTER, 0);
	CHECK(strstr(until("done"), R ":results:\n: DECLARE @v int = 7;\n: (1 row affected)\n| v |\n|---|\n| 7 |\n:end:\n"));
	CHECK(!sql_declare(&e, "@v"));

	/* the note edited while the server works: the block found again below a
	   new line, between its copies; with one of them gone, or its text
	   changed, the answer goes to the split and not under other SQL */
#define W "#+begin_src sql\nwaitfor delay '00:00:00.3'\nselect 5 as five\n#+end_src\n"
#define A "\n#+RESULTS:\n| five |\n|------|\n|    5 |\n"
	note(W "a\n" W "b\n" W);
	CHECK(f5(6) == 1 && strstr(e.msg, "running on ms") && f5(1) == 1 && strstr(e.msg, "is running"));
	CHECK(!core_buf_edit(&e, e.buf, 0, 0, "new\n\n", 5));
	CHECK(!strcmp(until("done"), "new\n\n" W "a\n" W A "\nb\n" W));
	note(W "a\n" W);
	CHECK(f5(1) == 1 && !core_buf_edit(&e, e.buf, 0, strlen(W), "", 0) && !strcmp(until("changed while it ran"), "a\n" W));
	CHECK(strstr(results(), "\xe2\x94\x82 five\n") && strstr(e.wins->next->buf->status, "\xe2\x9c\x93 Query executed successfully \xc2\xb7 1 row") && !core_win_goto(&e, 'w', 2) && !core_close(&e, 0));
	note("ab\n" W);
	CHECK(f5(2) == 1 && !core_buf_edit(&e, e.buf, 3 + 15, 0, " :eval no", 9) && strstr(until("changed while it ran"), "#+begin_src sql :eval no\nwait") && !strstr(T, "RESULTS"));
	CHECK(!core_win_goto(&e, 'w', 2) && !core_close(&e, 0));
	/* typing meanwhile: the cursor stays, and u takes back each by itself */
	note("ab\n" W);
	CHECK(f5(1) == 1);
	core_goto(&e, 0, 0);
	keys_feed(&e, 'i', 0), keys_feed(&e, 'x', 0);
	CHECK(holds(e.buf, A));
	keys_feed(&e, 'y', 0), keys_feed(&e, KEY_ESC, 0);
	CHECK(!strcmp(text(e.buf), "xyab\n" W A) && e.win->line == 0);
	keys_feed(&e, 'u', 0);
	CHECK(!strcmp(text(e.buf), "xab\n" W A) && (keys_feed(&e, 'u', 0), !strcmp(text(e.buf), "xab\n" W)) && (keys_feed(&e, 'u', 0), !strcmp(text(e.buf), "ab\n" W)));
	/* the cursor on the note's last line does not follow the answer down */
	note(W);
	CHECK(f5(3) == 1 && !strcmp(until("done"), W A) && e.win->line == 3);
	/* cancelled: the note as it was, and the session runs the next */
	note(W);
	CHECK(f5(1) == 1);
	for (int i = 0; i < 5; i++) loop_once(10);
	CHECK(sql_key(&e, KEY_CTRL_C) == 1 && !strcmp(until("cancelled"), W) && f5(1) == 1 && !strcmp(until("done"), W A));

	/* two connections at once: each answer under its own block; an open
	   transaction on either keeps the note's sessions */
	note(W B " :dbconnection pg\nbegin; select 6 as six\n" E_);
	CHECK(f5(1) == 1 && f5(6) == 1 && holds(e.buf, A) && !strcmp(T, W A "\n" B " :dbconnection pg\nbegin; select 6 as six\n" E_ R ":results:\n: (BEGIN)\n| six |\n|-----|\n|   6 |\n:end:\n"));
	CHECK(!strcmp(sql_status(&e, e.buf), "pg \xe2\x9c\x93 TRAN") && sql_txn(&e) && sql_disconnect(&e) == -1 && strstr(e.msg, "a transaction is open"));
	CHECK(gives(PG B "\nrollback\n" E_, 2, "done", R ": (ROLLBACK)\n") && !sql_txn(&e) && !sql_disconnect(&e) && !strcmp(sql_status(&e, e.buf), "pg"));
	/* :Connect: the blocks that name none */
	CHECK(!sql_connect(&e, "pg") && gives(B "\nselect 1 as pg\n" E_, 1, "done", R "| pg |\n|----|\n|  1 |\n"));

	/* another buffer's text is not the note's: the answer still goes there;
	   the note gone, it says so */
	CHECK(!sql_connect(&e, "ms"));
	note(W), put("x.txt", "x\n");
	Buf *b = e.buf;
	CHECK(f5(1) == 1 && !core_edit_file(&e, "x.txt", 0) && holds(b, A) && !strcmp(text(e.buf), "x\n"));
	CHECK(!core_buf_goto(&e, b->nr));
	note(W);
	CHECK(f5(1) == 1 && !core_edit_file(&e, "x.txt", 0) && !core_buf_delete(&e, b->nr, 1) && !strcmp(until("the note is closed"), "x\n"));
	core_free(&e);
	ended = 1;
	return 0;
}
